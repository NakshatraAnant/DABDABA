import { afterAll, afterEach, beforeAll, describe, expect, it } from 'vitest';
import { Harness, key } from '../helpers/harness';
import { silentLogger } from '../helpers/fakeNk';
import { C, historyMissions } from '../../src/domain/content';
import { featuredFor } from '../../src/domain/store';
import { rotationWeekIndex } from '../../src/domain/time';
import { SLUR_TOKENS } from '../../src/domain/wordlists';
import { MIGRATIONS, runMigrations } from '../../src/migrate';
import { RPC_TABLE } from '../../src/registry';
import { purchaseNotificationGoogle } from '../../src/rpc/store';
import { beforeChannelJoin, beforeChannelMessageSend } from '../../src/rpc/social';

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

describe('start-up', () => {
	it('running the migrations again applies nothing', () => {
		const r = runMigrations(h.db);
		expect(Number(r.applied)).toBe(0);
		expect(r.skipped.length).toBe(MIGRATIONS.length);
	});
});

describe('authorisation of every RPC', () => {
	it('server RPCs refuse every user session and client RPCs refuse calls without one', () => {
		const user = h.player().userId;
		for (const id of Object.keys(RPC_TABLE)) {
			if (id.startsWith('srv_')) expect([id, h.fail(id, user)]).toEqual([id, 'server_only']);
			else expect([id, h.fail(id, null)]).toEqual([id, 'session_required']);
		}
	});
	it('no client RPC that names a character accepts somebody else’s', () => {
		const a = h.player({ level: 20 });
		const b = h.player({ level: 20 });
		const calls: [string, object][] = [
			['inventory_list', {}],
			['challan_list', {}],
			['job_list', {}],
			['bank_deposit', { amount: 1 }],
			['bank_withdraw', { amount: 1 }],
			['bank_transfer', { amount: 100, to_character_id: b.charId }],
			['property_pay_rent', { pay_from: 'cash' }],
			['faction_leave', {}],
			['character_delete', { permanent_death: true }],
		];
		for (const [id, p] of calls) expect([id, h.fail(id, b.userId, { character_id: a.charId, idempotency_key: key(), ...p })]).toEqual([id, 'character_not_found']);
	});
	it('refuses bad amounts', () => {
		const p = h.player();
		for (const amount of [-5, 0, 1.5, '10', null, 1e18]) expect(h.fail('bank_deposit', p.userId, { character_id: p.charId, amount, idempotency_key: key() })).toBeTruthy();
	});
});

describe('characters', () => {
	it('names are unique per server', () => {
		h.player({ name: 'Ravi Kadam' });
		expect(() => h.player({ name: 'ravi kadam' })).toThrow();
		expect(h.player({ name: 'Ravi Kadam', server: 'mumbai-2' }).charId).toBeTruthy();
	});
	it('saved state never carries money', () => {
		const p = h.player();
		const before = h.wallet(p.userId, p.charId);
		h.srv('srv_character_save', { character_id: p.charId, state: { cash: 999999, bank: 999999, gold: 999, x: 1, y: 2, z: 3 } });
		expect(h.wallet(p.userId, p.charId)).toEqual(before);
		expect(h.pg.query('SELECT state::text AS s FROM characters WHERE id = $1', [p.charId]).rows[0].s).not.toContain('999999');
	});
});

describe('licences and arrest', () => {
	it('a licence needs the receipts bought at the counter, in order', () => {
		const p = h.player({ level: 5 });
		h.fund(p.charId, 100000);
		const grant = (kind: string) => ({ character_id: p.charId, licence_class: 'auto', kind });
		expect(h.fail('srv_licence_grant', null, grant('learner'))).toBeTruthy();
		const buy = (item: string) => {
			const s = C.shops.shops.find((x) => x.items.indexOf(item) >= 0)!;
			const it = C.prices.items.find((x) => x.id === item)!;
			const total = Math.round(it.price! * (1 + (s.price_modifier_percent || 0) / 100));
			h.call('shop_buy', p.userId, { character_id: p.charId, shop_id: s.id, item_id: item, quantity: 1, pay_from: 'cash', expected_total: total, idempotency_key: key() });
		};
		buy('doc_learner_licence');
		h.srv('srv_licence_grant', grant('learner'));
		expect(h.fail('srv_licence_grant', null, grant('full'))).toBeTruthy();
		buy('doc_licence_issue');
		h.srv('srv_licence_grant', grant('full'));
		expect(h.call('job_list', p.userId, { character_id: p.charId }).jobs.find((j: any) => j.id === 'auto_driver').unlocked).toBe(true);
	});
	it('arrest then bail takes the bail price once', () => {
		const p = h.player();
		h.fund(p.charId, 1000000);
		h.srv('srv_arrest_record', { character_id: p.charId, charges: [C.wanted.crimes[0].id], fir_level: 2, arresting_officer: 'npc_police', idempotency_key: key() });
		const before = h.wallet(p.userId, p.charId).cash;
		const k = key();
		h.srv('srv_bail_pay', { character_id: p.charId, idempotency_key: k });
		const after = h.wallet(p.userId, p.charId).cash;
		expect(after).toBeLessThan(before);
		h.srv('srv_bail_pay', { character_id: p.charId, idempotency_key: k });
		expect(h.wallet(p.userId, p.charId).cash).toBe(after);
		expect(h.fail('srv_bail_pay', null, { character_id: p.charId, idempotency_key: key() })).toBe('record_not_found');
	});
});

describe('what the game server reports', () => {
	it('reads an inventory, records crimes, and opens one cheating report for refused shots', () => {
		const p = h.player();
		expect(h.srv('srv_inventory_list', { character_id: p.charId }).items).toEqual([]);
		const crime = C.wanted.crimes.find((c) => c.id === 'murder')!;
		const r = h.srv('srv_heat_event', { character_id: p.charId, kind: 'crime', crime_id: 'murder' });
		expect(r).toMatchObject({ street_rep: crime.street_rep, civic_rep: crime.civic_rep, flagged: true });
		const a = h.srv('srv_heat_event', { character_id: p.charId, kind: 'hit_validation', ref: 'range x10' });
		expect([a.flagged, a.street_rep]).toEqual([true, crime.street_rep]);
		expect(h.srv('srv_heat_event', { character_id: p.charId, kind: 'hit_validation', ref: 'range x20' }).flagged).toBe(false);
	});
	it('a phone that reports an under-18 player closes the account, and can never prove an adult', () => {
		const p = h.player();
		const adult = () => h.pg.query('SELECT verified_adult AS v FROM account_profiles WHERE user_id = $1', [p.userId]).rows[0].v;
		h.call('account_age_signal', p.userId, { status: 'adult' });
		expect(adult()).toBe(false);
		h.srv('srv_set_verified_adult', { user_id: p.userId, verified: true });
		expect(adult()).toBe(true);
		h.call('account_age_signal', p.userId, { status: 'under_18' });
		expect(adult()).toBe(false);
		expect(h.fail('wallet_get', p.userId, { character_id: p.charId })).toBe('below_minimum_age');
		expect(h.srv('srv_moderation_poll', { user_ids: [p.userId] }).players[0]).toMatchObject({ kick: true, reason: 'below_minimum_age' });
		// Their rights over their own data stay open, and support can correct a mistake.
		expect(JSON.stringify(h.call('account_export_data', p.userId))).toContain(p.charId);
		h.srv('srv_set_verified_adult', { user_id: p.userId, verified: true });
		expect(h.wallet(p.userId, p.charId)).toBeTruthy();
	});
});

describe('voice rooms', () => {
	const PUID = '0002' + 'ab'.repeat(14);
	const eos = { EOS_DEPLOYMENT_ID: 'dep', EOS_CLIENT_ID: 'id', EOS_CLIENT_SECRET: 'secret' };
	const join = (userId: string) => ({ user_id: userId, server_id: 'mumbai-1' });
	const withEos = (known: () => Record<string, string>, f: () => void) => {
		const old = h.env;
		const oldHttp = h.nk.httpHandler;
		h.env = { ...old, ...eos };
		h.nk.httpHandler = (url, method) => {
			const reply = (o: unknown, code = 200) => ({ code, headers: {}, body: JSON.stringify(o) });
			if (url.endsWith('/oauth/token')) return reply({ access_token: 'client' });
			if (url.includes('/user/v1/accounts')) return reply({ ids: known() });
			if (method === 'delete') return { code: 204, headers: {}, body: '' };
			return reply({ clientBaseUrl: 'wss://media.example', participants: [{ puid: PUID, token: 'room-token', hardMuted: false }] });
		};
		try {
			f();
		} finally {
			h.env = old;
			h.nk.httpHandler = oldHttp;
		}
	};
	it('open only for players the server has verified as adults', () => {
		const p = h.player();
		withEos(() => ({ [p.userId]: PUID }), () => {
			expect(h.fail('srv_voice_join', null, join(p.userId))).toBe('not_verified_adult');
			expect(h.fail('voice_identity', p.userId)).toBe('not_verified_adult');
			h.srv('srv_set_verified_adult', { user_id: p.userId, verified: true });
			expect(h.call('voice_identity', p.userId)).toEqual({ sub: p.userId });
			const r = h.srv('srv_voice_join', join(p.userId));
			expect(r).toMatchObject({ status: 'ready', room: 'mumbai-1', participant_id: PUID });
			expect(JSON.parse(r.credentials)).toEqual({ client_base_url: 'wss://media.example', participant_token: 'room-token' });
			expect(h.srv('srv_voice_leave', join(p.userId)).removed).toBe(true);
			h.srv('srv_set_verified_adult', { user_id: p.userId, verified: false });
			expect(h.fail('srv_voice_join', null, join(p.userId))).toBe('not_verified_adult');
		});
	});
	it('a mute covers voice, a shadow mute joins silently, and a missing voice account is reported', () => {
		const p = h.player();
		h.srv('srv_set_verified_adult', { user_id: p.userId, verified: true });
		withEos(() => ({}), () => expect(h.srv('srv_voice_join', join(p.userId))).toEqual({ status: 'no_account' }));
		withEos(() => ({ [p.userId]: PUID }), () => {
			h.pg.query('UPDATE account_profiles SET shadow_muted = true WHERE user_id = $1', [p.userId]);
			h.srv('srv_voice_join', join(p.userId));
			expect(h.nk.httpCalls[h.nk.httpCalls.length - 1].body).toContain('"hardMuted":true');
			h.pg.query('UPDATE account_profiles SET chat_muted_until_ms = $2 WHERE user_id = $1', [p.userId, h.now + 60_000]);
			expect(h.fail('srv_voice_join', null, join(p.userId))).toBe('voice_muted');
		});
	});
	it('stay shut without a voice service', () => {
		const p = h.player();
		h.srv('srv_set_verified_adult', { user_id: p.userId, verified: true });
		expect(h.fail('srv_voice_join', null, join(p.userId))).toBe('voice_unavailable');
	});
});

describe('faction leadership', () => {
	const seat = (rank: number, faction = 'laal_topi') => {
		const p = h.player({ level: 20 });
		h.srv('srv_faction_set_rank', { character_id: p.charId, faction_id: faction, rank });
		return p;
	};
	const set = (by: any, target: any, rank: number) => ({ character_id: by.charId, target_character_id: target.charId, rank });
	it('leaders promote, demote and remove members below them, and every step is logged', () => {
		const boss = seat(10);
		const member = seat(2);
		expect(h.call('faction_promote', boss.userId, set(boss, member, 5)).member.rank).toBe(5);
		expect(h.call('faction_promote', boss.userId, set(boss, member, 3)).member.rank).toBe(3);
		const list = h.call('faction_members', member.userId, { character_id: member.charId });
		expect(list).toMatchObject({ my_rank: 3, can_manage: false });
		expect(list.members.map((m: any) => m.character_id)).toEqual(expect.arrayContaining([boss.charId, member.charId]));
		expect(h.srv('srv_moderation_poll', { user_ids: [member.userId], character_ids: [member.charId] }).factions).toEqual([{ character_id: member.charId, faction_id: 'laal_topi', rank: 3 }]);
		h.call('faction_remove', boss.userId, { character_id: boss.charId, target_character_id: member.charId });
		expect(h.srv('srv_moderation_poll', { user_ids: [member.userId], character_ids: [member.charId] }).factions).toEqual([{ character_id: member.charId, faction_id: null, rank: 0 }]);
		const log = h.call('faction_log', boss.userId, { character_id: boss.charId }).log.slice(0, 3);
		expect(log.map((l: any) => [l.action, l.old_rank, l.new_rank])).toEqual([['remove', 3, null], ['demote', 5, 3], ['promote', 2, 5]]);
		expect(() => h.pg.query("UPDATE faction_log SET action = 'join' WHERE id = $1", [log[0].id])).toThrow(/append-only/);
	});
	it('nobody reaches their own rank, above it, or into another faction', () => {
		const officer = seat(8);
		const equal = seat(8);
		const low = seat(1);
		const rival = seat(1, 'bichhoo_company');
		expect(h.fail('faction_promote', officer.userId, set(officer, low, 8))).toBe('rank_too_low');
		expect(h.fail('faction_promote', officer.userId, set(officer, equal, 1))).toBe('rank_too_low');
		expect(h.fail('faction_remove', officer.userId, { character_id: officer.charId, target_character_id: equal.charId })).toBe('rank_too_low');
		expect(h.fail('faction_promote', officer.userId, set(officer, rival, 2))).toBe('not_member');
		expect(h.fail('faction_promote', low.userId, set(low, rival, 1))).toBe('rank_too_low');
		expect(h.fail('faction_log', low.userId, { character_id: low.charId })).toBe('rank_too_low');
		expect(h.fail('faction_promote', officer.userId, set(low, rival, 1))).toBe('character_not_found');
	});
});

describe('tourist guide', () => {
	const PLACE = 'H122';
	const facts = (over: Record<string, unknown> = {}) => ({ place_id: PLACE, stops: 4, duration_s: 180, npc_visitors: 2, visitor_character_ids: [], ...over });
	const tour = (charId: string, over: Record<string, unknown> = {}) => ({ character_id: charId, job_id: 'tour_guide', idempotency_key: key(), task: facts(over) });
	const t = C.jobs.jobs.find((j) => j.id === 'tour_guide')!.task as any;
	const guide = () => {
		const p = h.player({ level: 5 });
		h.pg.query('INSERT INTO guide_licences (user_id, place_id, knowledge, licensed, updated_ms) VALUES ($1, $2, 50, true, $3)', [p.userId, PLACE, h.now]);
		return p;
	};
	it('needs the mission and quiz for that very site', () => {
		const p = h.player({ level: 5 });
		expect(h.fail('srv_job_task', null, tour(p.charId))).toBe('job_locked');
		h.pg.query('INSERT INTO guide_licences (user_id, place_id, knowledge, licensed, updated_ms) VALUES ($1, $2, 50, false, $3)', [p.userId, PLACE, h.now]);
		expect(h.fail('srv_job_task', null, tour(p.charId))).toBe('job_locked');
		const g = guide();
		expect(h.fail('srv_job_task', null, tour(g.charId, { place_id: 'H012' }))).toBe('guide_licence_required');
		expect(h.srv('srv_job_task', tour(g.charId, { duration_s: 300 })).pay).toBe(t.base_pay + 4 * t.per_stop + 2 * t.per_npc_visitor);
	});
	it('pays for each visiting player once a day, and never for the guide', () => {
		const g = guide();
		const v = h.player();
		const group = { visitor_character_ids: [v.charId, g.charId], npc_visitors: 0, duration_s: 600 };
		const first = h.srv('srv_job_task', tour(g.charId, group));
		expect(first.requested).toBe(t.base_pay + 4 * t.per_stop + t.per_player_visitor);
		h.advance(700_000);
		expect(h.srv('srv_job_task', tour(g.charId, group)).requested).toBe(t.base_pay + 4 * t.per_stop);
	});
	it('refuses empty, rushed and oversized tours, and stays under the pay cap', () => {
		const g = guide();
		expect(h.fail('srv_job_task', null, tour(g.charId, { npc_visitors: 0 }))).toBe('no_visitors');
		expect(h.fail('srv_job_task', null, tour(g.charId, { stops: 1 }))).toBe('too_short');
		expect(h.fail('srv_job_task', null, tour(g.charId, { duration_s: 10 }))).toBe('implausible_speed');
		expect(h.fail('srv_job_task', null, tour(g.charId, { npc_visitors: 8, visitor_character_ids: [h.player().charId] }))).toBe('bad_task');
		const quick = h.srv('srv_job_task', tour(g.charId, { npc_visitors: 8, duration_s: 60 }));
		expect(quick.capped).toBe(true);
		expect(quick.pay).toBeLessThanOrEqual(110);
	});
});

describe('store details', () => {
	it('cosmetics cost Gold, only while featured, and only once', () => {
		const p = h.player();
		const c = featuredFor(rotationWeekIndex(h.now))[0];
		const buy = { cosmetic_id: c.id, idempotency_key: key() };
		expect(h.fail('store_buy_cosmetic', p.userId, buy)).toBe('insufficient_funds');
		const big = C.store.gold_packs[C.store.gold_packs.length - 1];
		h.call('iap_validate', p.userId, { sku: big.sku, purchase_token: `t-${key()}` });
		const g0 = h.wallet(p.userId, p.charId).gold;
		const r = h.call('store_buy_cosmetic', p.userId, { ...buy, idempotency_key: key() });
		expect(r.owned).toContain(c.id);
		expect(h.wallet(p.userId, p.charId).gold).toBe(g0 - c.gold);
		expect(h.fail('store_buy_cosmetic', p.userId, { ...buy, idempotency_key: key() })).toBe('already_owned');
		const off = C.store.cosmetics.find((x) => x.store && !featuredFor(rotationWeekIndex(h.now)).some((f) => f.id === x.id));
		if (off) expect(h.fail('store_buy_cosmetic', p.userId, { cosmetic_id: off.id, idempotency_key: key() })).toBe('not_in_rotation');
	});
	it('a Google refund notification takes the Gold back', () => {
		const p = h.player();
		const token = `t-${key()}`;
		h.call('iap_validate', p.userId, { sku: C.store.gold_packs[0].sku, purchase_token: token });
		purchaseNotificationGoogle(h.ctx(null), silentLogger, h.nk, { transactionId: `GPA.${token}`, refundTime: h.now } as any, '{}');
		expect(h.wallet(p.userId, p.charId).gold).toBe(0);
	});
	it('the paid pass track needs the paid pass', () => {
		const p = h.player();
		for (let i = 0; i < 10; i++) h.srv('srv_pass_xp', { user_id: p.userId, xp: 10000, source: 'event', idempotency_key: key() });
		expect(h.fail('pass_claim', p.userId, { tier: 5, track: 'premium' })).toBe('pass_not_owned');
		h.call('iap_validate', p.userId, { sku: 'season_pass_premium', purchase_token: `t-${key()}` });
		const first = h.call('pass_claim', p.userId, { tier: 5, track: 'premium' });
		const gold = h.wallet(p.userId, p.charId).gold;
		// Claiming again answers the same and grants nothing.
		expect(h.call('pass_claim', p.userId, { tier: 5, track: 'premium' })).toEqual(first);
		expect(h.wallet(p.userId, p.charId).gold).toBe(gold);
		expect(Number(h.pg.query('SELECT count(*)::int AS n FROM pass_claims WHERE user_id = $1', [p.userId]).rows[0].n)).toBe(1);
	});
});

describe('factions', () => {
	it('officers move faction money only inside their own faction, and it stays balanced', () => {
		const p = h.player({ level: 20 });
		const q = h.player({ level: 20 });
		h.srv('srv_faction_set_rank', { character_id: p.charId, faction_id: 'bichhoo_company', rank: 10 });
		h.fund(p.charId, 5000, 'bank');
		h.call('faction_bank_deposit', p.userId, { character_id: p.charId, amount: 3000, idempotency_key: key() });
		expect(h.fail('faction_bank_withdraw', q.userId, { character_id: q.charId, amount: 100, idempotency_key: key() })).toBeTruthy();
		expect(h.fail('faction_bank_withdraw', p.userId, { character_id: p.charId, amount: 3001, idempotency_key: key() })).toBe('insufficient_funds');
		h.call('faction_bank_withdraw', p.userId, { character_id: p.charId, amount: 3000, idempotency_key: key() });
	});
});

describe('chat hook', () => {
	const send = (userId: string, message: string) =>
		beforeChannelMessageSend(h.ctx(userId), silentLogger, h.nk, { channelMessageSend: { channelId: 'c', content: JSON.stringify({ message }) } } as any);
	it('passes clean text, drops slurs, and silences muted players', () => {
		const p = h.player();
		expect(send(p.userId, 'Namaste, kaise ho?')).toBeTruthy();
		expect(send(p.userId, `hey ${SLUR_TOKENS[0]}`)).toBeFalsy();
		expect(send(p.userId, 'x'.repeat(501))).toBeFalsy();
		const mod = h.player();
		h.srv('srv_mod_grant', { user_id: mod.userId, role: 'moderator' });
		h.call('mod_action', mod.userId, { action: 'mute', reason: 'spam', target_user_id: p.userId, duration_minutes: 10 });
		expect(send(p.userId, 'hello')).toBeFalsy();
		h.advance(600_001);
		expect(send(p.userId, 'hello')).toBeTruthy();
	});
});

describe('chat room doors', () => {
	const join = (userId: string, target: string, type = 1) =>
		!!beforeChannelJoin(h.ctx(userId), silentLogger, h.nk, { channelJoin: { target, type, persistence: false, hidden: false } });
	it('opens city rooms to people of that city only', () => {
		const p = h.player();
		expect(['city.mumbai-1', 'chirp.mumbai-1', 'zone.mumbai-1.bazaar_lanes'].map((r) => join(p.userId, r))).toEqual([true, true, true]);
		expect(['city.delhi-1', 'secret', 'city.mumbai-1.x', 'zone.mumbai-1', ''].map((r) => join(p.userId, r))).toEqual([false, false, false, false, false]);
		expect(join('00000000-0000-4000-8000-000000000000', 'city.mumbai-1')).toBe(false);
	});
	it('wants a radio for public radio and membership for faction radio', () => {
		const p = h.player();
		expect(join(p.userId, 'radio.mumbai-1.4465')).toBe(false);
		h.pg.query("INSERT INTO inventory (character_id, item_id, quantity) VALUES ($1, 'gear_radio', 1)", [p.charId]);
		expect(join(p.userId, 'radio.mumbai-1.4465')).toBe(true);
		h.pg.query('DELETE FROM inventory WHERE character_id = $1', [p.charId]);
		expect(join(p.userId, 'fr.0123456789abcdef')).toBe(false);
		h.srv('srv_faction_set_rank', { character_id: p.charId, faction_id: 'police', rank: 1 });
		expect(join(p.userId, 'fr.0123456789abcdef')).toBe(true);
	});
	it('keeps blocked players out of direct messages', () => {
		const p = h.player();
		const q = h.player();
		expect(join(p.userId, q.userId, 2)).toBe(true);
		h.call('block_player', q.userId, { target_user_id: p.userId });
		expect(join(p.userId, q.userId, 2)).toBe(false);
	});
});

describe('police case book', () => {
	it('gives a restarted server its cases back, and forgets servers that are gone', () => {
		const server_id = 'mumbai-cases';
		expect(h.srv('srv_cases_load', { server_id }).book).toBeNull();
		h.srv('srv_cases_save', { server_id, book: { cases: [{ caseId: 'a' }], warrants: [] } });
		h.srv('srv_cases_save', { server_id, book: { cases: [{ caseId: 'b' }], warrants: [] } });
		expect(h.srv('srv_cases_load', { server_id }).book.cases).toEqual([{ caseId: 'b' }]);
		h.advance(8 * 86_400_000);
		h.srv('srv_process_deletions', {});
		expect(h.srv('srv_cases_load', { server_id }).book).toBeNull();
	});
});

describe('bank statement', () => {
	it('lists cash and bank movements newest first and is private', () => {
		const p = h.player();
		h.fund(p.charId, 1000, 'cash');
		h.call('bank_deposit', p.userId, { character_id: p.charId, amount: 400, idempotency_key: key() });
		const { entries } = h.call('bank_statement', p.userId, { character_id: p.charId });
		const deposit = entries.filter((e: any) => e.reason === 'bank_deposit');
		expect(deposit.map((e: any) => [e.currency, e.delta]).sort()).toEqual([['bank', 400], ['cash', -400]]);
		expect(entries[0].id).toBeGreaterThan(entries[entries.length - 1].id);
		const older = h.call('bank_statement', p.userId, { character_id: p.charId, before_id: entries[0].id }).entries;
		expect(older[0].id).toBe(entries[1].id);
		expect(h.fail('bank_statement', h.player().userId, { character_id: p.charId })).toBeTruthy();
	});
});

describe('Edgegap session start', () => {
	const mission = historyMissions().find((m) => m.status === 'full')!.id;
	const req = { mission_id: mission, return: { server_id: 'mumbai-1', x: 0, y: 0, z: 0, yaw: 0 } };
	const withEnv = (env: Record<string, string>, f: () => void) => {
		const old = h.env;
		h.env = { DABDABA_ALLOW_UNREVIEWED_STORY: 'on', ...env };
		try {
			f();
		} finally {
			h.env = old;
		}
	};
	const env = { EDGEGAP_API_TOKEN: 'test-token', EDGEGAP_APP_NAME: 'app', EDGEGAP_APP_VERSION: 'v1', EDGEGAP_STATUS_POLLS: '2' };
	it('deploys, waits for the port and returns the address', () => {
		withEnv(env, () => {
			const p = h.player();
			h.nk.httpHandler = (url) =>
				url.endsWith('/v1/deploy')
					? { code: 200, headers: {}, body: '{"request_id":"r1"}' }
					: { code: 200, headers: {}, body: JSON.stringify({ current_status: 'Status.READY', fqdn: 'r1.example.test', ports: { gameport: { external: 31000 } } }) };
			expect(h.call('history_start_session', p.userId, req)).toMatchObject({ host: 'r1.example.test', port: 31000, status: 'ready' });
		});
	});
	it('one player cannot start servers without limit', () => {
		withEnv(env, () => {
			const p = h.player();
			let deploys = 0;
			h.nk.httpHandler = (url) => {
				if (url.endsWith('/v1/deploy')) deploys++;
				return { code: 200, headers: {}, body: '{"request_id":"r1"}' };
			};
			h.call('history_start_session', p.userId, req);
			expect(h.fail('history_start_session', p.userId, req)).toBe('cooldown');
			for (let i = 1; i < 5; i++) {
				h.advance(61_000);
				h.call('history_start_session', p.userId, req);
			}
			h.advance(61_000);
			expect(h.fail('history_start_session', p.userId, req)).toBe('cooldown');
			expect(deploys).toBe(5);
			h.advance(3600_000);
			h.call('history_start_session', p.userId, req);
		});
	});
	it('nobody can invite someone they blocked or who blocked them', () => {
		const p = h.player();
		const q = h.player();
		h.call('block_player', q.userId, { target_user_id: p.userId });
		expect(h.fail('history_start_session', p.userId, { ...req, party_user_ids: [q.userId] })).toBe('user_not_found');
		expect(h.fail('history_start_session', q.userId, { ...req, party_user_ids: [p.userId] })).toBe('user_not_found');
	});
	it('reports a clear error when unconfigured or refused', () => {
		withEnv({}, () => expect(h.fail('history_start_session', h.player().userId, req)).toBe('session_unavailable'));
		withEnv(env, () => {
			h.nk.httpHandler = () => ({ code: 503, headers: {}, body: 'busy' });
			expect(h.fail('history_start_session', h.player().userId, req)).toBe('session_unavailable');
		});
	});
});
