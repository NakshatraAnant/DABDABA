import { afterAll, afterEach, beforeAll, describe, expect, it } from 'vitest';
import { Harness, key } from '../helpers/harness';
import { C, historyMissions, job } from '../../src/domain/content';
import { gameDaysToMs } from '../../src/domain/time';
import { resolveMission } from '../../src/domain/history';
import { signSessionToken } from '../../src/domain/jwt';
import { PLAY_PACKAGE, SESSION_KEY } from '../helpers/harness';

let h: Harness;
beforeAll(() => {
	h = new Harness();
});
afterAll(async () => {
	await h.close();
});
afterEach(() => {
	// Whatever a test did, the books must still balance.
	expect(h.verify()).toEqual([]);
});

const auto = job('auto_driver')!;
const fare = (charId: string, over: Record<string, unknown> = {}, k = key()) => ({
	character_id: charId,
	job_id: 'auto_driver',
	idempotency_key: k,
	task: { distance_m: 3000, duration_s: 300, fare_mode: 'meter', ...over },
});

describe('jobs', () => {
	it('VIP changes neither XP nor pay (D-804)', () => {
		const vip = C.store.vip.find((v) => v.sku === 'vip_plus_monthly')!;
		const work = (active: boolean) => {
			const p = h.player({ level: 5 });
			h.grantLicence(p.charId, 'auto');
			if (active) h.pg.query('INSERT INTO vip_status (user_id, sku, active_until_ms) VALUES ($1, $2, $3)', [p.userId, vip.sku, h.now + 86400_000]);
			return h.srv('srv_job_task', fare(p.charId));
		};
		const [plain, paid] = [work(false), work(true)];
		expect(paid.xp).toBe(plain.xp);
		expect(paid).not.toHaveProperty('xp_bonus');
		for (const v of C.store.vip) expect(Object.keys(v).filter((k) => /bonus|multiplier/.test(k))).toEqual([]);
		expect([paid.xp, paid.pay]).toEqual([plain.xp, plain.pay]);
	});
	it('pays from the tables, never above the per-minute cap, and replays safely', () => {
		const p = h.player({ level: 5 });
		expect(h.fail('srv_job_task', null, fare(p.charId))).toBe('job_locked');
		h.grantLicence(p.charId, 'auto');
		h.advance(3600_000);
		const before = h.wallet(p.userId, p.charId).cash;
		const k = key();
		const a = h.srv('srv_job_task', fare(p.charId, {}, k));
		const paid = h.wallet(p.userId, p.charId).cash - before;
		expect(paid).toBeGreaterThan(0);
		expect(paid).toBeLessThanOrEqual(auto.max_pay_per_minute * 5);
		expect(h.srv('srv_job_task', fare(p.charId, {}, k))).toEqual(a);
		expect(h.wallet(p.userId, p.charId).cash - before).toBe(paid);
	});

	it('refuses teleport speed and tasks inside the cooldown', () => {
		const p = h.player({ level: 5 });
		h.grantLicence(p.charId, 'auto');
		h.advance(3600_000);
		expect(h.fail('srv_job_task', null, fare(p.charId, { distance_m: 20000, duration_s: 60 }))).toBe('implausible_speed');
		h.srv('srv_job_task', fare(p.charId));
		expect(['cooldown', 'task_overlap']).toContain(h.fail('srv_job_task', null, fare(p.charId)));
	});

	it('a long shift stays inside the rate cap in total', () => {
		const p = h.player({ level: 5 });
		h.grantLicence(p.charId, 'auto');
		h.advance(3600_000);
		const before = h.wallet(p.userId, p.charId).cash;
		const t0 = h.now;
		for (let i = 0; i < 8; i++) {
			h.advance(90_000);
			try {
				h.srv('srv_job_task', fare(p.charId, { distance_m: 1800, duration_s: 88 }));
			} catch (e) {
				expect((e as { message: string }).message).toBe('rate_cap');
			}
		}
		const minutes = (h.now - t0) / 60_000 + 2;
		expect(h.wallet(p.userId, p.charId).cash - before).toBeLessThanOrEqual(auto.max_pay_per_minute * minutes);
	});
});

describe('law', () => {
	const serious = C.fines.offences.find((o) => o.serious && !o.suspends_licence)!;
	const issue = (charId: string, offence: string, ref: string) =>
		h.srv('srv_challan_issue', { character_id: charId, offence_id: offence, issued_by: 'camera', evidence: { kind: 'camera', ref } });

	it('the same evidence issues one challan; repeats cost the repeat fine', () => {
		const p = h.player();
		const a = issue(p.charId, serious.id, 'cam-1');
		expect(issue(p.charId, serious.id, 'cam-1').challan.id).toBe(a.challan.id);
		expect(a.challan.amount).toBe(serious.fine);
		expect(issue(p.charId, serious.id, 'cam-2').challan.amount).toBe(serious.repeat_fine);
	});

	it('enough serious offences suspend the licence, which locks driving jobs', () => {
		const p = h.player({ level: 5 });
		h.grantLicence(p.charId, 'auto');
		const n = C.economy.licence.serious_offences_for_suspension;
		let last: any;
		for (let i = 0; i < n; i++) {
			last = issue(p.charId, serious.id, `s-${i}`);
			expect(last.licence.status).toBe(i === n - 1 ? 'suspended' : 'valid');
		}
		expect(h.fail('srv_job_task', null, fare(p.charId))).toBe('job_locked');
		h.advance(gameDaysToMs(C.economy.licence.suspension_game_days) + 1);
		const after = issue(p.charId, serious.id, 'later');
		expect(after.licence.status).not.toBe('valid');
	});

	it('paying a challan sinks exactly its amount, once', () => {
		const p = h.player();
		h.fund(p.charId, 100000, 'bank');
		const c = issue(p.charId, serious.id, 'pay-1').challan;
		const before = h.wallet(p.userId, p.charId).bank;
		h.call('challan_pay', p.userId, { character_id: p.charId, challan_ids: [c.id], pay_from: 'bank', idempotency_key: key() });
		expect(before - h.wallet(p.userId, p.charId).bank).toBe(c.amount);
		expect(h.fail('challan_pay', p.userId, { character_id: p.charId, challan_ids: [c.id], pay_from: 'bank', idempotency_key: key() })).toBe('challan_not_found');
	});

	it('a shop till pays within its range and then cools down', () => {
		const p = h.player({ level: 5 });
		const s = C.shops.shops.find((x) => x.robbable && x.till_cash)!;
		const before = h.wallet(p.userId, p.charId).cash;
		h.srv('srv_robbery_payout', { character_ids: [p.charId], shop_id: s.id, stage_completed: 'till', idempotency_key: key() });
		const got = h.wallet(p.userId, p.charId).cash - before;
		expect(got).toBeGreaterThanOrEqual(s.till_cash![0]);
		expect(got).toBeLessThanOrEqual(s.till_cash![1]);
		expect(h.fail('srv_robbery_payout', null, { character_ids: [p.charId], shop_id: s.id, stage_completed: 'till', idempotency_key: key() })).toBe('cooldown');
	});

	it('new players cannot be robbed', () => {
		const victim = h.player({ playtimeS: 600 });
		const robber = h.player();
		h.fund(victim.charId, 500);
		expect(
			h.fail('srv_cash_transfer', null, { from_character_id: victim.charId, to_character_id: robber.charId, amount: 100, reason: 'robbery', idempotency_key: key() }),
		).toBe('new_player_protected');
	});
});

describe('property', () => {
	it('a flat has one owner per server and needs level and money', () => {
		const f = C.properties.flats[0];
		const low = h.player({ level: f.min_level - 1 });
		const a = h.player({ level: f.min_level });
		const b = h.player({ level: f.min_level });
		for (const p of [low, a, b]) h.fund(p.charId, f.price * 2, 'bank');
		const buy = (p: { charId: string }) => ({ character_id: p.charId, flat_id: f.id, pay_from: 'bank', idempotency_key: key() });
		expect(h.fail('property_buy_flat', low.userId, buy(low))).toBe('level_too_low');
		h.call('property_buy_flat', a.userId, buy(a));
		const before = h.wallet(b.userId, b.charId);
		expect(h.fail('property_buy_flat', b.userId, buy(b))).toBe('flat_owned');
		expect(h.wallet(b.userId, b.charId)).toEqual(before);
	});

	it('a room has one tenant', () => {
		const r = C.properties.rooms[0];
		const a = h.player({ level: 20 });
		const b = h.player({ level: 20 });
		h.fund(a.charId, 200000);
		h.fund(b.charId, 200000);
		h.call('property_rent_room', a.userId, { character_id: a.charId, room_id: r.id, pay_from: 'cash', idempotency_key: key() });
		expect(h.fail('property_rent_room', b.userId, { character_id: b.charId, room_id: r.id, pay_from: 'cash', idempotency_key: key() })).toBe('room_taken');
	});
});

describe('store', () => {
	const pack = C.store.gold_packs[0];

	it('grants a pack once per token and takes it back on refund, leaving a debt for spent Gold', () => {
		const p = h.player();
		const token = `tok-${key()}`;
		const a = h.call('iap_validate', p.userId, { sku: pack.sku, purchase_token: token });
		expect(a.gold).toBeGreaterThan(0);
		const again = h.call('iap_validate', p.userId, { sku: pack.sku, purchase_token: token });
		expect(again.gold).toBe(a.gold);
		const other = h.player();
		expect(h.fail('iap_validate', other.userId, { sku: pack.sku, purchase_token: token })).toBe('purchase_other_user');
		h.pg.query(`SELECT ledger_post_group($1, 'test_spend', '{}'::jsonb, $2::jsonb)`, [
			`spend:${key()}`,
			JSON.stringify([
				{ owner_kind: 'account', owner_id: p.userId, currency: 'gold', delta: -1 },
				{ owner_kind: 'system', owner_id: 'gold_sink', currency: 'gold', delta: 1 },
			]),
		]);
		h.srv('srv_iap_refund', { purchase_token: token });
		expect(h.wallet(p.userId, p.charId).gold).toBe(0);
		expect(h.fail('iap_validate', p.userId, { sku: pack.sku, purchase_token: token })).toBe('purchase_refunded');
		// The next pack first settles the one Gold that was spent before the refund.
		const next = h.call('iap_validate', p.userId, { sku: pack.sku, purchase_token: `tok-${key()}` });
		expect(next.gold).toBeGreaterThanOrEqual(pack.gold - 1);
		expect(next.gold).toBeLessThan(a.gold);
	});

	it('refuses tokens Google refuses and unknown products', () => {
		const p = h.player();
		h.nk.invalidTokens.add('bad-token');
		expect(h.fail('iap_validate', p.userId, { sku: pack.sku, purchase_token: 'bad-token' })).toBe('purchase_invalid');
		expect(h.fail('iap_validate', p.userId, { sku: 'cash_pack_1', purchase_token: 'x' })).toBe('sku_unknown');
	});

	it('what a player buys or loses shows up in the wardrobe the game server reads', () => {
		const p = h.player();
		const wardrobe = () => h.srv('srv_inventory_list', { character_id: p.charId }).wardrobe;
		expect(wardrobe()).toEqual([]);
		h.pg.query("INSERT INTO cosmetics_owned (user_id, cosmetic_id, source, created_ms) VALUES ($1, 'outfit_diya_gold_kurta', 'store', 1)", [p.userId]);
		expect(wardrobe()).toEqual(['outfit_diya_gold_kurta']);
		h.pg.query('UPDATE cosmetics_owned SET revoked = true WHERE user_id = $1', [p.userId]);
		expect(wardrobe()).toEqual([]);
	});

	it('one Google purchase is granted once, however the receipt text is written', () => {
		const p = h.player();
		const token = `tok-${key()}`;
		const receipt = { packageName: PLAY_PACKAGE, productId: pack.sku, purchaseToken: token };
		// Unreal's Google Play plugin sends the receipt as base64 inside a small JSON envelope.
		const wrapped = JSON.stringify({ receiptData: Buffer.from(JSON.stringify(receipt)).toString('base64'), signature: 's' });
		const first = h.call('iap_validate', p.userId, { sku: pack.sku, purchase_token: JSON.stringify(receipt) });
		for (const again of [token, JSON.stringify(receipt, null, 2), JSON.stringify({ ...receipt, note: 'x' }), wrapped]) {
			const r = h.call('iap_validate', p.userId, { sku: pack.sku, purchase_token: again });
			expect(r.duplicate).toBe(true);
			expect(r.gold).toBe(first.gold);
		}
	});

	it('refuses a receipt from another app, for another product, or one Google names differently', () => {
		const p = h.player();
		const receipt = { packageName: PLAY_PACKAGE, productId: pack.sku, purchaseToken: `tok-${key()}` };
		const refused = (r: object) => h.fail('iap_validate', p.userId, { sku: pack.sku, purchase_token: JSON.stringify(r) });
		expect(refused({ ...receipt, packageName: 'com.example.other' })).toBe('purchase_invalid');
		expect(refused({ ...receipt, productId: C.store.gold_packs[1].sku })).toBe('purchase_invalid');
		expect(refused({ packageName: PLAY_PACKAGE, productId: pack.sku })).toBe('purchase_invalid');
		expect(h.fail('iap_validate', p.userId, { sku: pack.sku, purchase_token: '{not json' })).toBe('purchase_invalid');
	});

	it('purchases never change Cash or bank', () => {
		const p = h.player();
		const before = h.wallet(p.userId, p.charId);
		h.call('iap_validate', p.userId, { sku: pack.sku, purchase_token: `tok-${key()}` });
		h.call('iap_validate', p.userId, { sku: C.store.vip[0].sku, purchase_token: `tok-${key()}` });
		const after = h.wallet(p.userId, p.charId);
		expect([after.cash, after.bank]).toEqual([before.cash, before.bank]);
	});

	it('VIP Gold is claimed once a day and only by VIPs', () => {
		const p = h.player();
		expect(h.fail('vip_claim_daily', p.userId)).toBe('vip_inactive');
		h.call('iap_validate', p.userId, { sku: C.store.vip[0].sku, purchase_token: `tok-${key()}` });
		const g0 = h.wallet(p.userId, p.charId).gold;
		h.call('vip_claim_daily', p.userId);
		const g1 = h.wallet(p.userId, p.charId).gold;
		expect(g1).toBeGreaterThan(g0);
		h.call('vip_claim_daily', p.userId);
		expect(h.wallet(p.userId, p.charId).gold).toBe(g1);
		h.advance(86400_000);
		h.call('vip_claim_daily', p.userId);
		expect(h.wallet(p.userId, p.charId).gold).toBe(g1 + (g1 - g0));
	});

	it('the starter pack is sold once per account', () => {
		const p = h.player();
		h.call('iap_validate', p.userId, { sku: 'starter_pack', purchase_token: `tok-${key()}`, character_id: p.charId });
		expect(h.fail('iap_validate', p.userId, { sku: 'starter_pack', purchase_token: `tok-${key()}`, character_id: p.charId })).toBe('already_owned');
	});

	it('rewarded ads pay nothing while the server switch is off, which is the default', () => {
		const p = h.player();
		const ad = { character_id: p.charId, reward_id: 'fuel_topup', ad_unit: 'u', ad_impression_id: key() };
		expect(h.env.DABDABA_REWARDED_ADS).toBeUndefined();
		expect(h.fail('ads_claim_reward', p.userId, ad)).toBe('ads_disabled');
		expect(h.srv('srv_ad_rewards_pending', { character_id: p.charId }).rewards ?? []).toEqual([]);
	});

	it('rewarded ads stop at the daily maximum and an impression counts once', () => {
		const p = h.player();
		const claim = (imp: string) => ({ character_id: p.charId, reward_id: 'fuel_topup', ad_unit: 'unit', ad_impression_id: imp });
		const max = C.store.rewarded_ads.daily_max;
		h.env.DABDABA_REWARDED_ADS = 'on';
		for (let i = 0; i < max; i++) h.call('ads_claim_reward', p.userId, claim(`${p.userId}-${i}`));
		expect(h.fail('ads_claim_reward', p.userId, claim(`${p.userId}-x`))).toBe('ad_daily_limit');
		const q = h.player();
		h.call('ads_claim_reward', q.userId, { ...claim(`${q.userId}-0`), character_id: q.charId });
		const n = () => Number(h.pg.query('SELECT count(*)::int AS n FROM ad_claims WHERE user_id = $1', [q.userId]).rows[0].n);
		try {
			h.call('ads_claim_reward', q.userId, { ...claim(`${q.userId}-0`), character_id: q.charId });
		} catch (e) {
			expect((e as { message: string }).message).toBe('ad_impression_used');
		}
		expect(n()).toBe(1);
	});

	it('one player cannot use another player’s ad impression', () => {
		const a = h.player();
		const b = h.player();
		const imp = key();
		h.call('ads_claim_reward', a.userId, { character_id: a.charId, reward_id: 'fuel_topup', ad_unit: 'u', ad_impression_id: imp });
		expect(h.fail('ads_claim_reward', b.userId, { character_id: b.charId, reward_id: 'fuel_topup', ad_unit: 'u', ad_impression_id: imp })).toBe('ad_impression_used');
	});
});

describe('history', () => {
	const mission = historyMissions().find((m) => resolveMission(m.id)?.startable)!.id;
	const back = { server_id: 'mumbai-1', x: 1, y: 2, z: 3, yaw: 0 };

	it('rewards a badge and guide knowledge but never money', () => {
		const p = h.player();
		const before = h.wallet(p.userId, p.charId);
		const s = h.call('history_start_session', p.userId, { mission_id: mission, return: back });
		const t = h.srv('srv_history_session_ticket', { ticket: s.ticket });
		expect(t.user_id).toBe(p.userId);
		expect(t.return).toEqual(back);
		// The session server needs the hero's face for the ancestor.
		expect(t.hero_name).toBeTruthy();
		expect(t.appearance).toBeTypeOf('object');
		const done = { user_id: p.userId, mission_id: t.mission_id, score: 90, checkpoint_count: 4, session_id: s.session_id, quiz_passed: true };
		const r = h.srv('srv_history_complete', done);
		expect(r.badge).toBeTruthy();
		expect(r.guides[0].licensed).toBe(true);
		expect(h.srv('srv_history_complete', done)).toEqual(r);
		expect(h.wallet(p.userId, p.charId)).toEqual(before);
		const money = h.pg.query(
			`SELECT count(*)::int AS n FROM ledger_entries e JOIN ledger_groups g ON g.entry_group = e.entry_group WHERE g.reason LIKE 'history%'`,
		).rows[0].n;
		expect(money).toBe(0);
	});

	it('a player outside the party cannot be credited, and tickets expire', () => {
		const p = h.player();
		const q = h.player();
		const s = h.call('history_start_session', p.userId, { mission_id: mission, return: back });
		const m = resolveMission(mission)!;
		expect(h.fail('srv_history_complete', null, { user_id: q.userId, mission_id: m.id, score: 50, checkpoint_count: 1, session_id: s.session_id })).toBe('not_in_session');
		h.advance(48 * 3600_000);
		expect(h.fail('srv_history_session_ticket', null, { ticket: s.ticket })).toBe('ticket_invalid');
	});

	it('outlines, unknown ids and bare dataset entries can never start as missions', () => {
		const p = h.player();
		const outline = historyMissions().find((m) => m.status !== 'full')!;
		for (const id of [outline.id, 'H001', 'nope']) expect(h.fail('history_start_session', p.userId, { mission_id: id, return: back })).toBe('mission_not_found');
	});
});

describe('accounts and moderation', () => {
	const consent = { consent_version: 'v1', consents: { analytics: false, crash_reports: false, personalised_ads: false } };

	it('refuses anyone who may be under 18, and stores nothing about them', () => {
		const year = new Date(h.now).getUTCFullYear();
		for (const born of [year - 10, year - 17, year - 18]) {
			const id = key();
			expect(h.fail('account_bootstrap', id, { birth_year: born, ...consent })).toBe('below_minimum_age');
			expect(h.pg.query('SELECT 1 FROM account_profiles WHERE user_id = $1', [id]).rows).toEqual([]);
		}
		expect(h.call('account_bootstrap', key(), { birth_year: year - 19, ...consent }).profile.birth_year).toBe(year - 19);
	});

	it('validates a session token and enforces the daily playtime limit', () => {
		const p = h.player();
		const token = signSessionToken({ uid: p.userId, exp: Math.floor(h.now / 1000) + 600 } as any, SESSION_KEY);
		const req = { token, character_id: p.charId, server_id: 'mumbai-1' };
		expect(h.srv('srv_session_validate', req).user_id).toBe(p.userId);
		// A first join has no saved state; after a save the next join gets it back, or the game would overwrite it.
		expect(h.srv('srv_session_validate', req).character.state).toEqual({});
		const state = { version: 1, needs: { hunger: 40 }, position: { x: 1, y: 2, z: 3, yaw: 90 } };
		h.srv('srv_character_save', { character_id: p.charId, state });
		expect(h.srv('srv_session_validate', req).character.state).toEqual(state);
		expect(h.fail('srv_session_validate', null, { ...req, token: token.slice(0, -3) + 'abc' })).toBe('invalid_token');
		h.call('account_set_limits', p.userId, { daily_limit_minutes: 30 });
		for (let i = 0; i < 6; i++) h.srv('srv_playtime_heartbeat', { user_id: p.userId, seconds: 300 });
		expect(h.fail('srv_session_validate', null, req)).toBe('playtime_limit_reached');
		h.call('account_set_limits', p.userId, { daily_limit_minutes: 0 });
		expect(h.srv('srv_session_validate', req).user_id).toBe(p.userId);
	});

	it('exports data and erases the account only after the grace period', () => {
		const p = h.player();
		expect(JSON.stringify(h.call('account_export_data', p.userId))).toContain(p.charId);
		expect(h.fail('account_delete_request', p.userId, { confirm: false })).toBe('confirm_required');
		h.call('account_delete_request', p.userId, { confirm: true });
		h.srv('srv_process_deletions');
		expect(h.nk.deletedAccounts).not.toContain(p.userId);
		h.advance(8 * 86400_000);
		h.srv('srv_process_deletions');
		expect(h.nk.deletedAccounts).toContain(p.userId);
		expect(h.pg.query('SELECT 1 FROM account_profiles WHERE user_id = $1 AND birth_year IS NOT NULL', [p.userId]).rows.length).toBe(0);
	});

	it('reports reach moderators and a ban blocks client calls', () => {
		const bad = h.player();
		const good = h.player();
		const mod = h.player();
		h.call('report_player', good.userId, { target_user_id: bad.userId, reason: 'random_killing' });
		expect(h.fail('mod_queue', good.userId, { status: 'open' })).toBe('not_moderator');
		h.srv('srv_mod_grant', { user_id: mod.userId, role: 'moderator' });
		expect(JSON.stringify(h.call('mod_queue', mod.userId, { status: 'open' }))).toContain(bad.userId);
		h.call('mod_action', mod.userId, { action: 'temp_ban', reason: 'test', target_user_id: bad.userId, duration_minutes: 60 });
		expect(h.fail('wallet_get', bad.userId, { character_id: bad.charId })).toBe('banned');
		h.advance(3600_001);
		expect(h.wallet(bad.userId, bad.charId).cash).toBeGreaterThan(0);
	});
});
