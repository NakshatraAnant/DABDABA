// The story campaign (docs/06_Story_campaign.md). The game server runs the story and reports each step here; this file
// checks the step against the graph, saves it, and pays the rewards once. Rewards are cosmetics and reputation only.
// A phone can read its own story and a friend's Bahi page, and nothing else.
import { Call, clientRpc, serverRpc } from '../handler';
import { Db, json, num, one, str } from '../db';
import { fail } from '../errors';
import { Action, runIdempotent } from '../ledger';
import { Character, listCharacters, requireCharacter, requireProfile } from '../repo';
import { C, CampaignMission, CampaignReputation } from '../domain/content';
import { ONLINE_CITY, StoryState, checkStep, endingFor, isFinished, isMissionFinished, isOpen, storyMission, unlockedBy } from '../domain/campaign';
import { Payload, optId, reqId, reqInt, reqUuid } from '../validate';

/** Nakama friend state for "both accepted". */
const FRIEND = 0;

export function loadStory(db: Db, userId: string): StoryState {
	const s: StoryState = { done: {}, flags: {}, choices: {} };
	for (const r of db.query("SELECT mission_id FROM campaign_progress WHERE user_id = $1 AND status = 'done'", [userId])) s.done[str(r, 'mission_id')] = true;
	for (const r of db.query('SELECT flag FROM campaign_flags WHERE user_id = $1', [userId])) s.flags[str(r, 'flag')] = true;
	for (const r of db.query('SELECT choice_id, option_id FROM campaign_choices WHERE user_id = $1', [userId])) s.choices[str(r, 'choice_id')] = str(r, 'option_id');
	return s;
}

/** The prologue opens the online city: until then a player cannot chat, trade or join a faction. */
export function isOnlineOpen(db: Db, userId: string): boolean {
	return unlockedBy(ONLINE_CITY, loadStory(db, userId));
}

export function requireOnlineCity(db: Db, userId: string): void {
	if (!isOnlineOpen(db, userId)) fail('online_locked');
}

/** The hero is the account's first character. If that one is gone for good, the story goes on with the next. */
function heroOf(db: Db, userId: string): Character {
	const all = listCharacters(db, userId).sort((a, b) => a.created_ms - b.created_ms);
	if (all.length === 0) return fail('character_not_found');
	const saved = one(db, 'SELECT character_id FROM campaign_heroes WHERE user_id = $1', [userId]);
	const kept = saved ? all.find((c) => c.id === str(saved, 'character_id')) : undefined;
	if (kept) return kept;
	const hero = all[0] as Character;
	db.exec('INSERT INTO campaign_heroes (user_id, character_id) VALUES ($1, $2) ON CONFLICT (user_id) DO UPDATE SET character_id = EXCLUDED.character_id', [userId, hero.id]);
	return hero;
}

function ownPage(db: Db, userId: string): { entry_id: string; created_ms: number }[] {
	return db.query('SELECT entry_id, created_ms FROM bahi_own_page WHERE user_id = $1 ORDER BY created_ms, entry_id', [userId]).map((r) => ({ entry_id: str(r, 'entry_id'), created_ms: num(r, 'created_ms') }));
}

function storyView(db: Db, userId: string): { [k: string]: unknown } {
	const s = loadStory(db, userId);
	const hero = heroOf(db, userId);
	const active = db.query("SELECT mission_id, objectives, checkpoint FROM campaign_progress WHERE user_id = $1 AND status = 'active' ORDER BY started_ms", [userId]);
	const end = one(db, 'SELECT ending_id FROM campaign_heroes WHERE user_id = $1', [userId]);
	return {
		hero_character_id: hero.id,
		done: C.campaign.missions.filter((m) => s.done[m.id]).map((m) => m.id),
		open: C.campaign.missions.filter((m) => !s.done[m.id] && isOpen(m, s)).map((m) => m.id),
		active: active.map((r) => ({ mission_id: str(r, 'mission_id'), objectives: json<{ [k: string]: number }>(r, 'objectives', {}), checkpoint: str(r, 'checkpoint') || null })),
		flags: Object.keys(s.flags).sort(),
		choices: s.choices,
		ending: end ? str(end, 'ending_id') || null : null,
		online_city: unlockedBy(ONLINE_CITY, s),
		bahi_app: unlockedBy('bahi_app', s),
		pages: C.campaign.missions.filter((m) => s.done[m.id]).reduce<string[]>((all, m) => all.concat(m.bahi_pages), []),
		own_page: ownPage(db, userId),
	};
}

function state(call: Call): { [k: string]: unknown } {
	requireProfile(call.db, call.userId);
	return storyView(call.db, call.userId);
}

/** A player's own page: for themselves, and for friends who both accepted. */
function page(call: Call, req: Payload): { [k: string]: unknown } {
	const target = req['user_id'] === undefined ? call.userId : reqUuid(req, 'user_id');
	if (target !== call.userId) {
		let cursor: string | undefined;
		let friend = false;
		do {
			const list = call.nk.friendsList(call.userId, 100, FRIEND, cursor);
			friend = (list.friends || []).some((f) => !!f.user && f.user.userId === target);
			cursor = list.cursor || undefined;
		} while (!friend && cursor);
		// The same answer whether the person exists or not.
		if (!friend) fail('user_not_found');
	}
	const hero = one(call.db, 'SELECT c.name FROM campaign_heroes h JOIN characters c ON c.id = h.character_id WHERE h.user_id = $1', [target]);
	return { user_id: target, hero_name: str(hero, 'name'), entries: ownPage(call.db, target) };
}

function reputationAction(characterId: string, r: CampaignReputation): Action {
	const p = C.economy.progression;
	return {
		sql: `UPDATE characters SET civic_rep = greatest(($1->>'lo')::int, least(($1->>'hi')::int, civic_rep + ($1->>'civic')::int)),
			street_rep = greatest(($1->>'lo')::int, least(($1->>'hi')::int, street_rep + ($1->>'street')::int)) WHERE id = $1->>'id'`,
		args: { id: characterId, lo: p.reputation_min, hi: p.reputation_max, civic: r.civic, street: r.street },
	};
}

const cosmeticAction = (userId: string, id: string, now: number): Action => ({
	sql: `INSERT INTO cosmetics_owned (user_id, cosmetic_id, source, created_ms) VALUES ($1->>'user_id', $1->>'cosmetic_id', 'story', ($1->>'now')::bigint)
		ON CONFLICT (user_id, cosmetic_id) DO NOTHING`,
	args: { user_id: userId, cosmetic_id: id, now },
});

export const ownPageAction = (userId: string, entry: string, now: number): Action => ({
	sql: `INSERT INTO bahi_own_page (user_id, entry_id, created_ms) VALUES ($1->>'user_id', $1->>'entry', ($1->>'now')::bigint) ON CONFLICT (user_id, entry_id) DO NOTHING`,
	args: { user_id: userId, entry, now },
});

/** Ends a mission and pays its rewards, once for ever however often it is called. */
function finishMission(call: Call, userId: string, m: CampaignMission, reached: { [k: string]: number }): void {
	const hero = heroOf(call.db, userId);
	const flags = m.flags.concat(m.objectives.filter((o) => o.flag && isFinished(o, reached)).map((o) => o.flag as string));
	runIdempotent(
		call.db,
		call.now,
		`campaign:${userId}:${m.id}`,
		() => {
			const actions: Action[] = [
				{
					sql: `INSERT INTO campaign_progress (user_id, mission_id, status, objectives, started_ms, step_ms, completed_ms)
						VALUES ($1->>'user_id', $1->>'mission_id', 'done', $1->'objectives', ($1->>'now')::bigint, ($1->>'now')::bigint, ($1->>'now')::bigint)
						ON CONFLICT (user_id, mission_id) DO UPDATE SET status = 'done', objectives = EXCLUDED.objectives, step_ms = EXCLUDED.step_ms, completed_ms = EXCLUDED.completed_ms`,
					args: { user_id: userId, mission_id: m.id, objectives: reached, now: call.now },
				},
				reputationAction(hero.id, m.reputation),
			];
			for (const flag of flags) {
				actions.push({
					sql: `INSERT INTO campaign_flags (user_id, flag, created_ms) VALUES ($1->>'user_id', $1->>'flag', ($1->>'now')::bigint) ON CONFLICT (user_id, flag) DO NOTHING`,
					args: { user_id: userId, flag, now: call.now },
				});
			}
			for (const id of m.cosmetics) actions.push(cosmeticAction(userId, id, call.now));
			if (m.unlocks.indexOf(ONLINE_CITY) >= 0) actions.push(ownPageAction(userId, 'arrived_in_city', call.now));
			if (m.ending) {
				const s = loadStory(call.db, userId);
				for (const f of flags) s.flags[f] = true;
				const ending = endingFor(s);
				if (!ending) return fail('story_out_of_order', 'no ending fits the choices made');
				actions.push({
					sql: `UPDATE campaign_heroes SET ending_id = $1->>'ending', ended_ms = ($1->>'now')::bigint WHERE user_id = $1->>'user_id'`,
					args: { user_id: userId, ending: ending.id, now: call.now },
				});
				actions.push(reputationAction(hero.id, ending.reputation));
				for (const id of ending.cosmetics) actions.push(cosmeticAction(userId, id, call.now));
			}
			// No money or item entries: the story pays only cosmetics and reputation.
			return { reason: 'campaign_mission', ref: { user_id: userId, mission_id: m.id }, actions };
		},
		() => ({}),
	);
	call.log.info('campaign_mission_done', { user: userId, mission: m.id });
}

/** The hero the game server is asking about. Other characters of the account live in the city but do not play the story. */
function heroCall(call: Call, req: Payload): string {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	if (heroOf(call.db, c.user_id).id !== c.id) fail('not_story_hero');
	return c.user_id;
}

function load(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const view = storyView(call.db, c.user_id);
	return { ...view, is_hero: view['hero_character_id'] === c.id, facts: { room_rented: hasRoom(call, c.id) } };
}

/** The rent was paid through the phone, so the game server has to ask about it. */
function hasRoom(call: Call, characterId: string): boolean {
	return !!one(call.db, 'SELECT 1 AS x FROM tenancies WHERE character_id = $1 AND paid_until_ms > $2', [characterId, call.now]);
}

/** What a phone may know about another player's hero: the face for the co-op chapter, and the name. */
export function heroLook(db: Db, userId: string): { hero_name: string; appearance: unknown } | null {
	if (listCharacters(db, userId).length === 0) return null;
	const r = one(db, 'SELECT name, appearance::text AS appearance FROM characters WHERE id = $1', [heroOf(db, userId).id]);
	return r ? { hero_name: str(r, 'name'), appearance: JSON.parse(str(r, 'appearance') || '{}') } : null;
}

function openMission(call: Call, userId: string, req: Payload): CampaignMission {
	const m = storyMission(reqId(req, 'mission_id'));
	if (!m) return fail('mission_not_found');
	if (!isOpen(m, loadStory(call.db, userId))) fail('story_locked');
	return m;
}

function start(call: Call, req: Payload): { [k: string]: unknown } {
	const userId = heroCall(call, req);
	const m = openMission(call, userId, req);
	// Chapters run on their own session server and finish through srv_history_complete.
	if (m.kind === 'history') fail('story_out_of_order', 'a chapter starts with history_start_session');
	call.db.exec(
		`INSERT INTO campaign_progress (user_id, mission_id, status, started_ms, step_ms) VALUES ($1, $2, 'active', $3, $3) ON CONFLICT (user_id, mission_id) DO NOTHING`,
		[userId, m.id, call.now],
	);
	return storyView(call.db, userId);
}

function objective(call: Call, req: Payload): { [k: string]: unknown } {
	const userId = heroCall(call, req);
	const m = storyMission(reqId(req, 'mission_id'));
	if (!m || m.kind === 'history') return fail('mission_not_found');
	const objectiveId = reqId(req, 'objective_id');
	const count = reqInt(req, 'count', 1, 1000);
	const row = one(call.db, 'SELECT status, objectives, step_ms FROM campaign_progress WHERE user_id = $1 AND mission_id = $2', [userId, m.id]);
	if (!row) return fail('story_locked', 'mission has not been started');
	// A repeat after a lost reply.
	if (str(row, 'status') === 'done') return storyView(call.db, userId);
	const reached = json<{ [k: string]: number }>(row, 'objectives', {});
	const o = m.objectives.find((x) => x.id === objectiveId);
	if (o && o.kind === 'choose' && !one(call.db, 'SELECT 1 AS x FROM campaign_choices WHERE user_id = $1 AND choice_id = $2', [userId, o.target])) fail('story_out_of_order', 'the choice has not been made');
	if (o && o.target === 'room_rented' && !hasRoom(call, reqId(req, 'character_id'))) fail('story_out_of_order', 'no room has been rented');
	const problem = checkStep(m, reached, objectiveId, count, call.now - num(row, 'step_ms'));
	if (problem || !o) return fail(problem || 'objective_not_found');
	const before = reached[o.id] || 0;
	if (count > before) {
		reached[o.id] = Math.min(count, o.count);
		const finished = isFinished(o, reached);
		// The old count is part of the condition, so two reports at once cannot both move the story.
		const changed = call.db.exec(
			`UPDATE campaign_progress SET objectives = jsonb_set(objectives, ARRAY[$3::text], to_jsonb($4::int)), step_ms = CASE WHEN $5::boolean THEN $6::bigint ELSE step_ms END,
				checkpoint = CASE WHEN $7::boolean THEN $3::text ELSE checkpoint END
			 WHERE user_id = $1 AND mission_id = $2 AND status = 'active' AND coalesce((objectives->>$3::text)::int, 0) = $8::int`,
			[userId, m.id, o.id, reached[o.id], finished, call.now, finished && o.checkpoint === true, before],
		);
		if (changed === 0) fail('conflict');
	}
	if (isMissionFinished(m, reached)) finishMission(call, userId, m, reached);
	return storyView(call.db, userId);
}

function choice(call: Call, req: Payload): { [k: string]: unknown } {
	const userId = heroCall(call, req);
	const c = C.campaign.choices.find((x) => x.id === reqId(req, 'choice_id'));
	const option = c && c.options.find((x) => x.id === reqId(req, 'option_id'));
	if (!c || !option) return fail('choice_not_found');
	if (!one(call.db, "SELECT 1 AS x FROM campaign_progress WHERE user_id = $1 AND mission_id = $2 AND status = 'active'", [userId, c.mission])) fail('story_locked');
	const made = one(call.db, 'SELECT option_id FROM campaign_choices WHERE user_id = $1 AND choice_id = $2', [userId, c.id]);
	if (made && c.permanent && str(made, 'option_id') !== option.id) fail('choice_made');
	call.db.exec(
		`INSERT INTO campaign_choices (user_id, choice_id, option_id, created_ms) VALUES ($1, $2, $3, $4)
		 ON CONFLICT (user_id, choice_id) DO ${c.permanent ? 'NOTHING' : 'UPDATE SET option_id = EXCLUDED.option_id, created_ms = EXCLUDED.created_ms'}`,
		[userId, c.id, option.id, call.now],
	);
	return storyView(call.db, userId);
}

/** Called by srv_history_complete: a chapter counts for the story only when the story had reached it. */
export function completeChapter(call: Call, userId: string, m: CampaignMission): boolean {
	if (!isOpen(m, loadStory(call.db, userId)) || listCharacters(call.db, userId).length === 0) return false;
	const first = m.objectives[0];
	finishMission(call, userId, m, first ? { [first.id]: first.count } : {});
	return true;
}

/** Milestones only the game server sees, such as a race win. Arrests, heists and season titles are written where they are recorded. */
const SERVER_MILESTONES = ['first_race_won'];

function milestone(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const entry = reqId(req, 'entry_id');
	if (SERVER_MILESTONES.indexOf(entry) < 0) fail('bad_payload', 'not a milestone a game server may report');
	writeMilestone(call.db, c.user_id, entry, call.now);
	return {};
}

export function writeMilestone(db: Db, userId: string, entry: string, now: number): void {
	db.exec('INSERT INTO bahi_own_page (user_id, entry_id, created_ms) VALUES ($1, $2, $3) ON CONFLICT (user_id, entry_id) DO NOTHING', [userId, entry, now]);
}

/** Test builds only: opens or resets the story for one player (console command Dabdaba.Story). */
function debug(call: Call, req: Payload): { [k: string]: unknown } {
	if (call.env['DABDABA_STORY_DEBUG'] !== 'on') fail('mission_not_found', 'story debug is off');
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const upTo = optId(req, 'complete_through');
	if (!upTo) {
		for (const table of ['campaign_progress', 'campaign_flags', 'campaign_choices']) call.db.exec(`DELETE FROM ${table} WHERE user_id = $1`, [c.user_id]);
		call.db.exec('UPDATE campaign_heroes SET ending_id = NULL, ended_ms = NULL WHERE user_id = $1', [c.user_id]);
		return storyView(call.db, c.user_id);
	}
	if (!storyMission(upTo)) fail('mission_not_found');
	const need = (id: string): void => {
		const m = storyMission(id) as CampaignMission;
		m.requires.forEach(need);
		// Progress only, with no rewards, so a test never leaves a player with things they did not earn.
		call.db.exec(
			`INSERT INTO campaign_progress (user_id, mission_id, status, started_ms, step_ms, completed_ms) VALUES ($1, $2, 'done', $3, $3, $3)
			 ON CONFLICT (user_id, mission_id) DO UPDATE SET status = 'done', completed_ms = EXCLUDED.completed_ms`,
			[c.user_id, m.id, call.now],
		);
	};
	need(upTo);
	return storyView(call.db, c.user_id);
}

export function rpcCampaignState(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('campaign_state', ctx, logger, nk, payload, state);
}
export function rpcBahiPage(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('bahi_page', ctx, logger, nk, payload, page);
}
export function rpcSrvCampaignLoad(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_campaign_load', ctx, logger, nk, payload, load);
}
export function rpcSrvCampaignStart(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_campaign_start', ctx, logger, nk, payload, start);
}
export function rpcSrvCampaignObjective(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_campaign_objective', ctx, logger, nk, payload, objective);
}
export function rpcSrvCampaignChoice(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_campaign_choice', ctx, logger, nk, payload, choice);
}
export function rpcSrvBahiMilestone(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_bahi_milestone', ctx, logger, nk, payload, milestone);
}
export function rpcSrvCampaignDebug(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_campaign_debug', ctx, logger, nk, payload, debug);
}
