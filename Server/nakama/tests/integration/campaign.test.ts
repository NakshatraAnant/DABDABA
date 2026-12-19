// The story campaign: order, timing, rewards, the choice and the endings (docs/06_Story_campaign.md).
import { afterAll, afterEach, beforeAll, describe, expect, it } from 'vitest';
import { Harness, key } from '../helpers/harness';
import { C, CampaignMission } from '../../src/domain/content';
import { checkStep, endingFor, isOpen, storyMission } from '../../src/domain/campaign';

let h: Harness;
beforeAll(() => {
	h = new Harness();
});
afterAll(async () => {
	await h.close();
});
afterEach(() => {
	expect(h.verify()).toEqual([]);
});

const RENT = C.prices.items.find((x) => x.id === 'rent_story_room')!.price as number;
const mission = (id: string): CampaignMission => storyMission(id) as CampaignMission;
const chars = (id: string) => h.pg.query('SELECT civic_rep, street_rep FROM characters WHERE id = $1', [id]).rows[0] as { civic_rep: number; street_rep: number };

/** Rents Shanta Tai's room, then hands back what it cost so a test can compare wallets. */
function rentStoryRoom(charId: string): void {
	const userId = (h.pg.query('SELECT user_id FROM characters WHERE id = $1', [charId]).rows[0] as { user_id: string }).user_id;
	h.fund(charId, RENT);
	h.call('property_rent_room', userId, { character_id: charId, room_id: 'room_shanta_tai', idempotency_key: key() });
}

/** Plays a present-day mission the way the game server reports it. */
function play(charId: string, id: string, skipOptional = false): Record<string, any> {
	h.srv('srv_campaign_start', { character_id: charId, mission_id: id });
	let out: Record<string, any> = {};
	for (const o of mission(id).objectives) {
		if (o.optional && skipOptional) continue;
		h.advance((o.min_seconds ?? 0) * 1000 + 1);
		if (o.target === 'room_rented') rentStoryRoom(charId);
		out = h.srv('srv_campaign_objective', { character_id: charId, mission_id: id, objective_id: o.id, count: o.count });
	}
	return out;
}
const PROLOGUE = ['p1_platform_1', 'p2_first_fare', 'p3_room_of_your_own', 'p4_city_hospital', 'p5_brass_key'];
const ret = { server_id: 'mumbai-1', x: 0, y: 0, z: 0, yaw: 0 };

function playChapter(userId: string, historyMission: string): Record<string, any> {
	h.advance(61_000);
	const s = h.call('history_start_session', userId, { mission_id: historyMission, return: ret });
	return h.srv('srv_history_complete', { user_id: userId, mission_id: historyMission, score: 80, checkpoint_count: 2, session_id: s.session_id, quiz_passed: true });
}

describe('the prologue', () => {
	it('opens the online city at the end and pays no money', () => {
		const p = h.player({ story: true });
		const before = h.wallet(p.userId, p.charId);
		expect(h.call('campaign_state', p.userId)).toMatchObject({ hero_character_id: p.charId, open: ['p1_platform_1'], online_city: false });
		expect(h.fail('bank_transfer', p.userId, { character_id: p.charId, to_character_id: h.player().charId, amount: 100, idempotency_key: key() })).toBe('online_locked');
		expect(h.fail('faction_apply', p.userId, { character_id: p.charId, faction_id: 'laal_topi', message: 'hi' })).toBe('online_locked');
		let last: Record<string, any> = {};
		for (const id of PROLOGUE) last = play(p.charId, id);
		expect(last).toMatchObject({ online_city: true, done: PROLOGUE, own_page: [{ entry_id: 'arrived_in_city' }] });
		expect(h.wallet(p.userId, p.charId)).toEqual(before);
		expect(chars(p.charId).civic_rep).toBe(PROLOGUE.reduce((n, id) => n + mission(id).reputation.civic, 0));
		const owned = h.pg.query('SELECT cosmetic_id FROM cosmetics_owned WHERE user_id = $1', [p.userId]).rows;
		expect(owned).toEqual([{ cosmetic_id: 'wallpaper_story_brass_key' }]);
	});

	it('lends the auto and the room only while the prologue lasts, and checks that the room was really rented', () => {
		const p = h.player({ story: true });
		const jobs = () => (h.call('job_list', p.userId, { character_id: p.charId }).jobs as { id: string; unlocked: boolean }[]).filter((j) => j.unlocked).map((j) => j.id);
		expect(jobs()).toContain('auto_driver');
		expect(jobs()).not.toContain('delivery_rider');
		play(p.charId, 'p1_platform_1');
		play(p.charId, 'p2_first_fare');
		h.srv('srv_campaign_start', { character_id: p.charId, mission_id: 'p3_room_of_your_own' });
		const step = (objective_id: string, count: number) => {
			h.advance(61_000);
			return { character_id: p.charId, mission_id: 'p3_room_of_your_own', objective_id, count };
		};
		h.srv('srv_campaign_objective', step('p3_o1_mess', 1));
		h.srv('srv_campaign_objective', step('p3_o2_fares', 3));
		expect(h.srv('srv_campaign_load', { character_id: p.charId }).facts).toEqual({ room_rented: false });
		expect(() => h.srv('srv_campaign_objective', step('p3_o3_room', 1))).toThrow(/story_out_of_order/);
		const room = (userId: string, charId: string) => h.call('property_list', userId, { character_id: charId, server_id: 'mumbai-1' }).rooms as { id: string; rent: number; mine: boolean }[];
		expect(room(p.userId, p.charId)).toMatchObject([{ id: 'room_shanta_tai', rent: RENT, mine: false }]);
		const rent = (charId: string, room_id: string) => ({ character_id: charId, room_id, pay_from: 'cash', idempotency_key: key() });
		expect(h.fail('property_rent_room', p.userId, rent(p.charId, 'room_chawl_a1'))).toBe('room_not_found');
		rentStoryRoom(p.charId);
		// Never taken: the next newcomer gets the same room.
		const next = h.player({ story: true });
		rentStoryRoom(next.charId);
		expect(room(p.userId, p.charId)).toMatchObject([{ id: 'room_shanta_tai', mine: true }]);
		const online = h.player();
		expect(room(online.userId, online.charId).some((r) => r.id === 'room_shanta_tai')).toBe(false);
		expect(h.fail('property_rent_room', online.userId, rent(online.charId, 'room_shanta_tai'))).toBe('room_not_found');
		expect(h.srv('srv_campaign_load', { character_id: p.charId }).facts).toEqual({ room_rented: true });
		h.srv('srv_campaign_objective', step('p3_o3_room', 1));
		h.env['DABDABA_STORY_DEBUG'] = 'on';
		h.srv('srv_campaign_debug', { character_id: p.charId, complete_through: 'p5_brass_key' });
		delete h.env['DABDABA_STORY_DEBUG'];
		expect(jobs()).not.toContain('auto_driver');
	});

	it('refuses steps out of order, too fast, or in a mission that is not open', () => {
		const p = h.player({ story: true });
		const step = (objective_id: string, count = 1, mission_id = 'p1_platform_1') => ({ character_id: p.charId, mission_id, objective_id, count });
		expect(h.fail('srv_campaign_objective', p.userId, step('p1_o1_arrive'))).toBe('server_only');
		expect(h.fail('srv_campaign_objective', null, step('p1_o1_arrive'))).toBe('story_locked');
		expect(h.fail('srv_campaign_start', null, { character_id: p.charId, mission_id: 'p3_room_of_your_own' })).toBe('story_locked');
		expect(h.fail('srv_campaign_start', null, { character_id: p.charId, mission_id: 'a2_1_lawyers_fee' })).toBe('story_locked');
		h.srv('srv_campaign_start', { character_id: p.charId, mission_id: 'p1_platform_1' });
		expect(h.fail('srv_campaign_objective', null, step('p1_o3_stand'))).toBe('story_out_of_order');
		expect(h.fail('srv_campaign_objective', null, step('nothing'))).toBe('objective_not_found');
		h.srv('srv_campaign_objective', step('p1_o1_arrive'));
		expect(h.fail('srv_campaign_objective', null, step('p1_o2_call'))).toBe('story_too_fast');
		h.advance(10_001);
		const s = h.srv('srv_campaign_objective', step('p1_o2_call'));
		expect(s.active).toEqual([{ mission_id: 'p1_platform_1', objectives: { p1_o1_arrive: 1, p1_o2_call: 1 }, checkpoint: 'p1_o2_call' }]);
	});

	it('counts partial progress, never backwards', () => {
		const p = h.player({ story: true });
		play(p.charId, 'p1_platform_1');
		h.srv('srv_campaign_start', { character_id: p.charId, mission_id: 'p2_first_fare' });
		const lesson = (count: number) => h.srv('srv_campaign_objective', { character_id: p.charId, mission_id: 'p2_first_fare', objective_id: 'p2_o1_lesson', count }).active[0].objectives;
		expect(lesson(2)).toEqual({ p2_o1_lesson: 2 });
		expect(lesson(1)).toEqual({ p2_o1_lesson: 2 });
		h.advance(31_000);
		expect(lesson(99)).toEqual({ p2_o1_lesson: 4 });
	});

	it('pays a finished mission once, however often it is reported', () => {
		const p = h.player({ story: true });
		play(p.charId, 'p1_platform_1');
		const rep = chars(p.charId);
		for (let i = 0; i < 3; i++) h.srv('srv_campaign_objective', { character_id: p.charId, mission_id: 'p1_platform_1', objective_id: 'p1_o3_stand', count: 1 });
		h.srv('srv_campaign_start', { character_id: p.charId, mission_id: 'p1_platform_1' });
		expect(chars(p.charId)).toEqual(rep);
	});

	it('belongs to the first character only', () => {
		const p = h.player({ story: true });
		h.advance(1000);
		const second = h.call('character_create', p.userId, { slot: 2, name: 'Second Person', server_id: 'mumbai-2', appearance: {} }).character.id as string;
		expect(h.fail('srv_campaign_start', null, { character_id: second, mission_id: 'p1_platform_1' })).toBe('not_story_hero');
		expect(h.srv('srv_campaign_load', { character_id: second })).toMatchObject({ is_hero: false, hero_character_id: p.charId });
		h.call('character_delete', p.userId, { character_id: p.charId, permanent_death: true });
		expect(h.srv('srv_campaign_load', { character_id: second })).toMatchObject({ is_hero: true });
	});
});

describe('history chapters', () => {
	it('open only when the story has reached them, and then advance it', () => {
		const p = h.player({ story: true });
		for (const id of PROLOGUE) play(p.charId, id);
		expect(h.fail('history_start_session', p.userId, { mission_id: 'flagship_01_kalinga', return: ret })).toBe('story_locked');
		play(p.charId, 'a1_1_sealed_house');
		expect(play(p.charId, 'a1_2_tin_trunk')).toMatchObject({ bahi_app: true, pages: ['bahi_vasu_cover'] });
		expect(playChapter(p.userId, 'flagship_01_kalinga')).toMatchObject({ story_advanced: true, badge: 'badge_kalinga' });
		const rep = chars(p.charId);
		// A replay keeps its badge and guide knowledge but does not pay the story again.
		playChapter(p.userId, 'flagship_01_kalinga');
		expect(chars(p.charId)).toEqual(rep);
		for (const id of ['a1_3_forged_papers', 'a1_4_advocate_shaikh', 'a1_5_first_page']) play(p.charId, id);
		const s = h.call('campaign_state', p.userId);
		expect(s.open).toEqual(['ch_quit_india']);
		expect(s.pages).toEqual(['bahi_vasu_cover', 'bahi_vasu']);
		expect(s.flags).toEqual(['case_filed', 'deed_photographed']);
		expect(playChapter(p.userId, 'quit_india_radio_1942').story_advanced).toBe(true);
		expect(h.call('campaign_state', p.userId).open).toEqual([]);
	});

	it('a friend who has not reached the page can come along without jumping ahead', () => {
		const host = h.player();
		const guest = h.player({ story: true });
		h.advance(61_000);
		const s = h.call('history_start_session', host.userId, { mission_id: 'flagship_01_kalinga', party_user_ids: [guest.userId], return: ret });
		const done = h.srv('srv_history_complete', { user_id: guest.userId, mission_id: 'flagship_01_kalinga', score: 50, checkpoint_count: 1, session_id: s.session_id });
		expect(done.story_advanced).toBe(false);
		expect(h.call('campaign_state', guest.userId).done).toEqual([]);
	});

	it('never start on a live server before the historians have signed', () => {
		const p = h.player();
		const env = h.env;
		h.env = { ...env, DABDABA_ALLOW_UNREVIEWED_STORY: '' };
		try {
			expect(h.fail('history_start_session', p.userId, { mission_id: 'flagship_01_kalinga', return: ret })).toBe('mission_in_review');
		} finally {
			h.env = env;
		}
	});
	it('take at most four players', () => {
		for (const m of C.campaign.missions.filter((x) => x.kind === 'history' && x.playable)) {
			expect((C.history_missions.missions.find((x) => x.id === m.history_mission) as { max_players: number }).max_players).toBeLessThanOrEqual(C.campaign.rules.max_coop_players);
		}
	});
});

describe('the choice and the endings', () => {
	it('every mix of choice and evidence has the ending the design says', () => {
		const end = (option: string, flags: string[]) => endingFor({ done: {}, choices: { copper_plate: option }, flags: Object.fromEntries(flags.map((f) => [f, true])) as Record<string, true> })?.id;
		expect(end('refuse', ['kalra_exposed', 'house_case_won'])).toBe('ending_house_saved');
		expect(end('refuse', ['kalra_exposed'])).toBe('ending_name_cleared');
		expect(end('sell', ['kalra_exposed', 'house_case_won'])).toBe('ending_deal');
		expect(end('refuse', [])).toBeUndefined();
	});

	it('a permanent choice cannot be changed, and the finale records one ending with cosmetic rewards', () => {
		const p = h.player();
		// Later acts are outlines today: open them here to prove the whole graph works before their content exists.
		const closed = C.campaign.missions.filter((m) => !m.playable);
		closed.forEach((m) => { m.playable = true; });
		try {
			const make = (option_id: string) => ({ character_id: p.charId, choice_id: 'copper_plate', option_id });
			expect(h.fail('srv_campaign_choice', null, make('refuse'))).toBe('story_locked');
			h.finishStory(p.userId, ['a4_3_dinner_with_kalra']);
			h.srv('srv_campaign_start', { character_id: p.charId, mission_id: 'a4_4_the_offer' });
			const decide = { character_id: p.charId, mission_id: 'a4_4_the_offer', objective_id: 'a4_4_o1_choice', count: 1 };
			expect(h.fail('srv_campaign_objective', null, decide)).toBe('story_out_of_order');
			expect(h.fail('srv_campaign_choice', null, make('burn_it'))).toBe('choice_not_found');
			h.srv('srv_campaign_choice', make('refuse'));
			h.srv('srv_campaign_choice', make('refuse'));
			expect(h.fail('srv_campaign_choice', null, make('sell'))).toBe('choice_made');
			h.srv('srv_campaign_objective', decide);
			h.finishStory(p.userId, ['ch_dandi', 'ch_kohima', 'ch_quit_india']);
			play(p.charId, 'a5_1_the_rooftop');
			play(p.charId, 'a5_2_free_voice');
			play(p.charId, 'a5_3_auction_yacht', true);
			const before = h.wallet(p.userId, p.charId);
			expect(play(p.charId, 'a5_4_last_page')).toMatchObject({ ending: 'ending_name_cleared' });
			expect(h.wallet(p.userId, p.charId)).toEqual(before);
			const owned = h.pg.query("SELECT cosmetic_id FROM cosmetics_owned WHERE user_id = $1 AND source = 'story' ORDER BY 1", [p.userId]).rows.map((r: any) => r.cosmetic_id);
			expect(owned).toEqual(['decor_story_tin_trunk', 'title_story_free_voice']);
		} finally {
			closed.forEach((m) => { m.playable = false; });
		}
	});

	it('an optional objective may be skipped but still counts while the mission runs', () => {
		const m = mission('a3_4_warehouse_heist');
		const reached = { a3_4_o1_enter: 1, a3_4_o2_trunk: 1 };
		expect(checkStep(m, reached, 'a3_4_o4_out', 1, 0)).toBeNull();
		expect(checkStep(m, reached, 'a3_4_o3_photos', 6, 0)).toBeNull();
		expect(isOpen(m, { done: {}, flags: {}, choices: {} })).toBe(false);
	});
});

describe('your own page of the Bahi', () => {
	it('writes first-time milestones from the server’s own records', () => {
		const officer = h.player({ level: 20 });
		const suspect = h.player();
		h.pg.query("INSERT INTO faction_members (character_id, server_id, faction_id, rank, joined_ms) VALUES ($1, 'mumbai-1', 'police', 1, $2)", [officer.charId, h.now]);
		const arrest = () => h.srv('srv_arrest_record', { character_id: suspect.charId, charges: [C.wanted.crimes[0]!.id], fir_level: 1, arresting_officer: officer.charId });
		arrest();
		h.advance(5000);
		arrest();
		h.srv('srv_bahi_milestone', { character_id: officer.charId, entry_id: 'first_race_won' });
		expect(h.fail('srv_bahi_milestone', null, { character_id: officer.charId, entry_id: 'first_heist' })).toBe('bad_payload');
		expect(h.call('bahi_page', officer.userId).entries.map((e: any) => e.entry_id)).toEqual(['first_arrest_made', 'first_race_won']);
	});

	it('friends can read it and strangers cannot', () => {
		const a = h.player();
		const b = h.player();
		expect(h.fail('bahi_page', b.userId, { user_id: a.userId })).toBe('user_not_found');
		h.nk.friends.set(b.userId, [a.userId]);
		expect(h.call('bahi_page', b.userId, { user_id: a.userId })).toMatchObject({ user_id: a.userId, entries: [] });
	});

	it('every entry the server can write has its words in the data', () => {
		const text = (C.campaign as unknown as { own_page: { id: string }[] }).own_page.map((e) => e.id).sort();
		expect(text).toEqual(['arrived_in_city', 'first_arrest_made', 'first_heist', 'first_race_won', 'first_season_title']);
	});
});

describe('debug and privacy', () => {
	it('the debug call works only where it is switched on, and gives no rewards', () => {
		const p = h.player({ story: true });
		const req = { character_id: p.charId, complete_through: 'a1_2_tin_trunk' };
		expect(h.fail('srv_campaign_debug', null, req)).toBe('mission_not_found');
		h.env['DABDABA_STORY_DEBUG'] = 'on';
		expect(h.srv('srv_campaign_debug', req)).toMatchObject({ online_city: true, bahi_app: true });
		expect(chars(p.charId)).toEqual({ civic_rep: 0, street_rep: 0 });
		expect(h.srv('srv_campaign_debug', { character_id: p.charId })).toMatchObject({ online_city: false, done: [] });
		delete h.env['DABDABA_STORY_DEBUG'];
	});
});
