// Characters: up to 3 per account, one per city server, names filtered (slurs, real public
// figures, impersonation) and unique per server; starting Cash from economy.json; the dedicated
// server's join check (srv_session_validate) and non-economic saves (srv_character_save).
import { Call, clientRpc, serverRpc } from '../handler';
import { one, num, str } from '../db';
import { fail } from '../errors';
import { Payload, reqBool, reqId, reqInt, reqObject, reqString } from '../validate';
import { mintCash, runIdempotent, walletFor } from '../ledger';
import {
	Character,
	activeBan,
	getProfile,
	isNewPlayer,
	licenceState,
	listCharacters,
	membership,
	playtimeToday,
	requireCharacter,
	requireOwnCharacter,
	requireProfile,
	wardrobeOf,
} from '../repo';
import { C } from '../domain/content';
import { checkName, cleanName, nameKey } from '../domain/textfilter';
import { isOnlineOpen } from './campaign';
import { verifySessionToken } from '../domain/jwt';

const MAX_APPEARANCE_BYTES = 8 * 1024;
const MAX_STATE_BYTES = 64 * 1024;
/** Keys the dedicated server may never write through a character save (money and items live in the ledger). */
const FORBIDDEN_STATE_KEYS = ['cash', 'bank', 'gold', 'wallet', 'money', 'items', 'inventory', 'vehicles', 'property', 'level_override'];

export function characterView(c: Character): { [k: string]: unknown } {
	return {
		id: c.id,
		slot: c.slot,
		server_id: c.server_id,
		name: c.name,
		level: c.level,
		xp: c.xp,
		street_rep: c.street_rep,
		civic_rep: c.civic_rep,
		appearance: c.appearance,
		created_ms: c.created_ms,
	};
}

function list(call: Call): { [k: string]: unknown } {
	return { characters: listCharacters(call.db, call.userId).map(characterView) };
}

function nameCheck(call: Call, req: Payload): { [k: string]: unknown } {
	const name = reqString(req, 'name', 64);
	const problem = checkName(name);
	if (problem) return { ok: false, reason: problem };
	const serverId = typeof req['server_id'] === 'string' ? (req['server_id'] as string) : null;
	if (serverId) {
		const taken = one(call.db, 'SELECT 1 AS t FROM characters WHERE server_id = $1 AND name_key = $2 AND deleted_ms IS NULL', [serverId, nameKey(name)]);
		if (taken) return { ok: false, reason: 'name_taken' };
	}
	return { ok: true };
}

function create(call: Call, req: Payload): { [k: string]: unknown } {
	requireProfile(call.db, call.userId);
	const slot = reqInt(req, 'slot', 1, C.economy.characters.max_per_account);
	const serverId = reqId(req, 'server_id');
	const rawName = reqString(req, 'name', 64);
	const appearance = reqObject(req, 'appearance');
	const appearanceJson = JSON.stringify(appearance);
	if (appearanceJson.length > MAX_APPEARANCE_BYTES) fail('bad_payload', 'appearance too large');
	const problem = checkName(rawName);
	if (problem) fail(problem);
	const name = cleanName(rawName);
	const key = nameKey(name);
	const existing = listCharacters(call.db, call.userId);
	if (existing.length >= C.economy.characters.max_per_account) fail('character_limit');
	if (existing.some((c) => c.slot === slot)) fail('slot_taken');
	if (existing.some((c) => c.server_id === serverId)) fail('server_taken');
	if (one(call.db, 'SELECT 1 AS t FROM characters WHERE server_id = $1 AND name_key = $2 AND deleted_ms IS NULL', [serverId, key])) fail('name_taken');

	const id = call.nk.uuidv4();
	const cur = C.economy.currency;
	runIdempotent(
		call.db,
		call.now,
		`character_start:${id}`,
		() => ({
			reason: 'character_start',
			ref: { character_id: id },
			actions: [
				{
					sql: `INSERT INTO characters (id, user_id, slot, server_id, name, name_key, appearance, created_ms)
						VALUES ($1->>'id', $1->>'user_id', ($1->>'slot')::int, $1->>'server_id', $1->>'name', $1->>'name_key', $1->'appearance', ($1->>'now')::bigint)`,
					args: { id, user_id: call.userId, slot, server_id: serverId, name, name_key: key, appearance, now: call.now },
				},
			],
			entries: mintCash(id, cur.starting_cash, 'cash').concat(mintCash(id, cur.starting_bank, 'bank')),
		}),
		() => ({}),
	);
	const c = requireCharacter(call.db, id);
	call.log.info('character_created', { character: id, server: serverId });
	return { character: characterView(c), wallet: walletFor(call.db, id, call.userId) };
}

function remove(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	if (reqBool(req, 'permanent_death') !== true) fail('permanent_death_required');
	// Permanent death happens only by the player's own choice (docs/01); the character's home and
	// seats are released so the server's limited supply goes back to others.
	call.db.exec('UPDATE characters SET deleted_ms = $2, permanent_death = true WHERE id = $1 AND deleted_ms IS NULL', [c.id, call.now]);
	call.db.exec('DELETE FROM property_ownership WHERE character_id = $1', [c.id]);
	call.db.exec('DELETE FROM tenancies WHERE character_id = $1', [c.id]);
	call.db.exec('DELETE FROM licence_passes WHERE character_id = $1', [c.id]);
	call.db.exec('DELETE FROM faction_members WHERE character_id = $1', [c.id]);
	call.db.exec("UPDATE faction_applications SET status = 'withdrawn' WHERE character_id = $1 AND status = 'pending'", [c.id]);
	call.log.info('character_deleted', { character: c.id });
	return {};
}

function clampInt(v: unknown, lo: number, hi: number, fallback: number): number {
	if (typeof v !== 'number' || !isFinite(v)) return fallback;
	return Math.max(lo, Math.min(hi, Math.floor(v)));
}

function save(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const state = reqObject(req, 'state');
	const clean: { [k: string]: unknown } = {};
	for (const k of Object.keys(state)) if (FORBIDDEN_STATE_KEYS.indexOf(k) < 0) clean[k] = state[k];
	const text = JSON.stringify(clean);
	if (text.length > MAX_STATE_BYTES) fail('bad_payload', 'state too large');
	const prog = C.economy.progression;
	const rep = (clean['reputation'] && typeof clean['reputation'] === 'object' ? clean['reputation'] : {}) as { [k: string]: unknown };
	const level = clampInt(clean['level'], 1, prog.max_level, c.level);
	const xp = clampInt(clean['xp'], 0, Number.MAX_SAFE_INTEGER, c.xp);
	const street = clampInt(rep['street'] !== undefined ? rep['street'] : clean['street_rep'], prog.reputation_min, prog.reputation_max, c.street_rep);
	const civic = clampInt(rep['civic'] !== undefined ? rep['civic'] : clean['civic_rep'], prog.reputation_min, prog.reputation_max, c.civic_rep);
	call.db.exec(
		'UPDATE characters SET state = $2::jsonb, level = $3, xp = $4, street_rep = $5, civic_rep = $6, saved_ms = $7 WHERE id = $1',
		[c.id, text, level, xp, street, civic, call.now],
	);
	return { saved: true, level, xp, street_rep: street, civic_rep: civic };
}

function sessionValidate(call: Call, req: Payload): { [k: string]: unknown } {
	const token = reqString(req, 'token', 4096);
	const characterId = reqId(req, 'character_id');
	const serverId = reqId(req, 'server_id');
	const key = call.env['DABDABA_SESSION_ENCRYPTION_KEY'] || '';
	if (!key) {
		call.log.error('session_key_missing', {});
		fail('internal', 'DABDABA_SESSION_ENCRYPTION_KEY is not set in runtime.env');
	}
	const v = verifySessionToken(token, key, call.now);
	if (!v.claims) fail('invalid_token', v.problem);
	const userId = v.claims.uid;
	const c = requireCharacter(call.db, characterId);
	if (c.user_id !== userId || c.server_id !== serverId) fail('character_not_found', 'not this player or not this server');
	const ban = activeBan(call.db, userId, call.now);
	if (ban) fail('banned', ban.until === null ? 'permanent' : `until ${ban.until}`);
	const p = getProfile(call.db, userId);
	if (!p) return fail('profile_missing');
	if (p.age_blocked) fail('below_minimum_age');
	const today = playtimeToday(call.db, userId, call.now);
	if (p.daily_limit_s > 0 && today >= p.daily_limit_s) fail('playtime_limit_reached');
	const m = membership(call.db, c.id);
	const jail = one(
		call.db,
		"SELECT id, fir_level, jail_minutes, jail_minutes_skipped FROM criminal_records WHERE character_id = $1 AND status = 'open' ORDER BY created_ms DESC LIMIT 1",
		[c.id],
	);
	const home = one(call.db, 'SELECT flat_id FROM property_ownership WHERE character_id = $1 AND server_id = $2', [c.id, serverId]);
	const room = one(call.db, 'SELECT room_id, paid_until_ms FROM tenancies WHERE character_id = $1 AND server_id = $2', [c.id, serverId]);
	const weapon = one(call.db, "SELECT expires_ms FROM character_documents WHERE character_id = $1 AND doc = 'weapon_licence'", [c.id]);
	return {
		user_id: userId,
		username: v.claims.usn,
		character: { ...characterView(c), state: c.state, wardrobe: wardrobeOf(call.db, c) },
		flags: {
			new_player: isNewPlayer(p),
			new_player_tag: isNewPlayer(p) ? C.economy.new_player_protection.tag : null,
			verified_adult: p.verified_adult,
			voice_eligible: p.verified_adult,
			banned: false,
			// Until the prologue is finished the player is alone in the story and the server keeps others away from them.
			online_city: isOnlineOpen(call.db, userId),
			muted: p.chat_muted_until_ms > call.now,
			muted_until: p.chat_muted_until_ms > call.now ? p.chat_muted_until_ms : null,
			shadow_muted: p.shadow_muted,
		},
		faction: m ? { faction_id: m.faction_id, rank: m.rank, on_duty: m.on_duty } : null,
		licences: licenceState(call.db, c.id, call.now),
		// Sites where this player passed the mission and the quiz, so may work as a guide.
		guide_places: call.db.query('SELECT place_id FROM guide_licences WHERE user_id = $1 AND licensed ORDER BY place_id', [userId]).map((r) => str(r, 'place_id')),
		weapon_licence: weapon !== null,
		home: home ? { flat_id: str(home, 'flat_id') } : room && num(room, 'paid_until_ms') > call.now ? { room_id: str(room, 'room_id').split(':')[0] } : null,
		jail: jail
			? {
					record_id: str(jail, 'id'),
					fir_level: num(jail, 'fir_level'),
					jail_minutes: num(jail, 'jail_minutes'),
					jail_minutes_skipped: num(jail, 'jail_minutes_skipped'),
				}
			: null,
		playtime: { today_s: today, daily_limit_s: p.daily_limit_s },
		wallet: walletFor(call.db, c.id, userId),
	};
}

export function rpcCharacterList(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('character_list', ctx, logger, nk, payload, list);
}
export function rpcCharacterCreate(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('character_create', ctx, logger, nk, payload, create);
}
export function rpcCharacterDelete(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('character_delete', ctx, logger, nk, payload, remove);
}
export function rpcNameCheck(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('name_check', ctx, logger, nk, payload, nameCheck);
}
export function rpcSrvCharacterSave(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_character_save', ctx, logger, nk, payload, save);
}
export function rpcSrvSessionValidate(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_session_validate', ctx, logger, nk, payload, sessionValidate);
}


