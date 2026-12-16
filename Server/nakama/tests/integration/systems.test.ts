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
import { beforeChannelMessageSend } from '../../src/rpc/social';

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
	it('a client age report can remove adult status but never grant it', () => {
		const p = h.player();
		const adult = () => h.pg.query('SELECT verified_adult AS v FROM account_profiles WHERE user_id = $1', [p.userId]).rows[0].v;
		h.call('account_age_signal', p.userId, { status: 'verified_adult', age_lower: 18, age_upper: 99 });
		expect(adult()).toBe(false);
		h.srv('srv_set_verified_adult', { user_id: p.userId, verified: true });
		expect(adult()).toBe(true);
		h.call('account_age_signal', p.userId, { status: 'supervised', age_lower: 13, age_upper: 15 });
		expect(adult()).toBe(false);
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

describe('Edgegap session start', () => {
	const mission = historyMissions().find((m) => m.status === 'full')!.id;
	const req = { mission_id: mission, return: { server_id: 'mumbai-1', x: 0, y: 0, z: 0, yaw: 0 } };
	const withEnv = (env: Record<string, string>, f: () => void) => {
		const old = h.env;
		h.env = env;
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
