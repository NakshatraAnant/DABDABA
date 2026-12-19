// Every remaining RPC at least once on its success path. A query that Postgres rejects only shows up when it runs:
// srv_faction_duty failed for everyone until a test called it.
import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import { Harness, key } from '../helpers/harness';
import { C } from '../../src/domain/content';
import { setRandom } from '../../src/clock';
import { quoteAtShop } from '../../src/domain/money';

let h: Harness;
beforeAll(() => {
	h = new Harness();
});
afterAll(async () => {
	expect(h.verify()).toEqual([]);
	await h.close();
});

describe('account and characters', () => {
	it('reads the profile and cancels a deletion', () => {
		const p = h.player();
		expect(h.call('account_get_profile', p.userId).profile.user_id).toBe(p.userId);
		expect(h.call('account_delete_cancel', p.userId).cancelled).toBe(false);
		h.call('account_delete_request', p.userId, { confirm: true });
		expect(h.call('account_delete_cancel', p.userId).cancelled).toBe(true);
	});

	it('lists characters without saved state, and frees the name only after permanent death', () => {
		const p = h.player({ name: 'Meera Joshi' });
		const listed = h.call('character_list', p.userId).characters;
		expect(listed.map((c: { id: string }) => c.id)).toEqual([p.charId]);
		expect(listed[0]).not.toHaveProperty('state');
		const check = { name: 'Meera Joshi', server_id: 'mumbai-1' };
		expect(h.call('name_check', p.userId, check)).toEqual({ ok: false, reason: 'name_taken' });
		expect(h.fail('character_delete', p.userId, { character_id: p.charId, permanent_death: false })).toBe('permanent_death_required');
		h.call('character_delete', p.userId, { character_id: p.charId, permanent_death: true });
		expect(h.call('character_list', p.userId).characters).toEqual([]);
		expect(h.call('name_check', p.userId, check)).toEqual({ ok: true });
	});
});

describe('wallet', () => {
	it('moves money between cash and bank', () => {
		const p = h.player();
		const start = h.wallet(p.userId, p.charId);
		h.fund(p.charId, 1000, 'bank');
		h.call('bank_withdraw', p.userId, { character_id: p.charId, amount: 400, idempotency_key: key() });
		expect(h.wallet(p.userId, p.charId)).toEqual({ cash: start.cash + 400, bank: start.bank + 600, gold: start.gold });
	});

	it('robs a player once per key, and never a new player', () => {
		const victim = h.player();
		const robber = h.player();
		const fresh = h.player({ playtimeS: 60 });
		const before = h.wallet(victim.userId, victim.charId).cash;
		const rob = { from_character_id: victim.charId, to_character_id: robber.charId, amount: 100, reason: 'robbery', idempotency_key: key() };
		h.srv('srv_cash_transfer', rob);
		h.srv('srv_cash_transfer', rob);
		expect(h.wallet(victim.userId, victim.charId).cash).toBe(before - 100);
		expect(h.fail('srv_cash_transfer', null, { ...rob, from_character_id: fresh.charId, idempotency_key: key() })).toBe('new_player_protected');
	});

	it('charges the hospital bill from bank, then cash, and waives the rest', () => {
		const p = h.player();
		const have = h.wallet(p.userId, p.charId);
		const bill = h.srv('srv_charge', { character_id: p.charId, item_id: 'hosp_surgery', pay_from: 'bank', quantity: 100, idempotency_key: key() });
		expect(bill.waived).toBe(bill.total - have.cash - have.bank);
		expect(h.wallet(p.userId, p.charId)).toMatchObject({ cash: 0, bank: 0 });
	});

	it('uses up an item and refuses one the character does not have', () => {
		const p = h.player();
		h.fund(p.charId, 10000);
		h.call('shop_buy', p.userId, { character_id: p.charId, shop_id: 'shop_chemist_bazaar', item_id: 'med_first_aid_kit', quantity: 2, pay_from: 'cash', expected_total: 2 * C.prices.items.find((i) => i.id === 'med_first_aid_kit')!.price!, idempotency_key: key() });
		const use = () => ({ character_id: p.charId, item_id: 'med_first_aid_kit', quantity: 1, idempotency_key: key() });
		expect(h.srv('srv_item_consume', use()).quantity).toBe(1);
		expect(h.srv('srv_item_consume', use()).quantity).toBe(0);
		expect(() => h.srv('srv_item_consume', use())).toThrow();
	});
});

describe('factions', () => {
	it('apply, list, review, promote and leave', () => {
		const join = (charId: string, rank: number) =>
			h.pg.query("INSERT INTO faction_members (character_id, faction_id, server_id, rank, joined_ms) VALUES ($1, 'police', 'mumbai-1', $2, 1)", [charId, rank]);
		const chief = h.player({ level: 30, civic: 50 });
		join(chief.charId, 10);
		const recruit = h.player({ level: 30, civic: 50 });
		const application = h.call('faction_apply', recruit.userId, { character_id: recruit.charId, faction_id: 'police' }).application;
		expect(h.call('faction_applications', chief.userId, { character_id: chief.charId }).applications.map((a: { id: string }) => a.id)).toEqual([application.id]);
		const review = h.call('faction_review', chief.userId, { character_id: chief.charId, application_id: application.id, approve: true });
		expect(review.member).toMatchObject({ character_id: recruit.charId, faction_id: 'police', rank: 1 });
		expect(h.fail('faction_promote', recruit.userId, { character_id: recruit.charId, target_character_id: chief.charId, rank: 1 })).toBe('rank_too_low');
		expect(h.call('faction_promote', chief.userId, { character_id: chief.charId, target_character_id: recruit.charId, rank: 2 }).member.rank).toBe(2);
		expect(h.srv('srv_faction_duty', { character_id: recruit.charId, on_duty: true })).toMatchObject({ member: { on_duty: true }, on_duty_count: 1 });
		expect(h.srv('srv_faction_duty', { character_id: recruit.charId, on_duty: false }).on_duty_count).toBe(0);
		h.call('faction_leave', recruit.userId, { character_id: recruit.charId });
		expect(h.fail('faction_leave', recruit.userId, { character_id: recruit.charId })).toBe('not_member');
	});
});

describe('police salary', () => {
	const MIN = 60000;
	const officer = () => {
		const p = h.player({ level: 5 });
		h.pg.query("INSERT INTO faction_members (character_id, faction_id, server_id, rank, joined_ms) SELECT id, 'police', server_id, 1, 1 FROM characters WHERE id = $1", [p.charId]);
		h.srv('srv_faction_duty', { character_id: p.charId, on_duty: true });
		return p;
	};
	const salary = (charId: string, minutes: number) => ({ character_id: charId, job_id: 'police_constable', task: { kind: 'salary', on_duty_s: minutes * 60 }, idempotency_key: key() });
	const arrest = (charId: string) => ({ character_id: charId, kind: 'arrest', ref: key(), idempotency_key: key() });

	it('pays in full when the only arrest came late in the shift', () => {
		const p = officer();
		h.advance(19 * MIN);
		expect(h.srv('srv_police_bonus', arrest(p.charId)).pay).toBe(300);
		h.advance(MIN);
		expect(h.srv('srv_job_task', salary(p.charId, 20)).pay).toBe(2000);
	});

	it('pays a second shift started right after the first, but never the same time twice', () => {
		const p = officer();
		h.advance(20 * MIN);
		expect(h.srv('srv_job_task', salary(p.charId, 20)).pay).toBe(2000);
		h.advance(5 * MIN);
		expect(h.fail('srv_job_task', null, salary(p.charId, 20))).toBe('salary_too_soon');
		h.advance(15 * MIN);
		expect(h.srv('srv_job_task', salary(p.charId, 20)).pay).toBe(2000);
	});
});

describe('law and documents', () => {
	it('lists challans, reads vehicle papers and ends a jail term', () => {
		const p = h.player();
		h.srv('srv_challan_issue', { character_id: p.charId, offence_id: 'no_helmet', issued_by: 'camera', evidence: { kind: 'camera', ref: key() } });
		expect(h.call('challan_list', p.userId, { character_id: p.charId }).challans).toHaveLength(1);
		const id = key();
		h.pg.query("INSERT INTO owned_vehicles (id, character_id, vehicle_row, plate, registered_ms, insurance_until_ms, created_ms) VALUES ($1, $2, $3, 'MH 01 TT 0001', $4, $5, $4)", [
			id, p.charId, C.vehicles.vehicles[0].id, h.now, h.now + 60000,
		]);
		const papers = h.srv('srv_vehicle_documents', { character_id: p.charId, vehicle_id: id });
		expect(papers).toMatchObject({ registered: true, driver_is_owner: true, unpaid_challans: 1, insurance: { valid: true }, puc: { valid: false } });
		h.srv('srv_arrest_record', { character_id: p.charId, charges: [C.wanted.crimes[0].id], fir_level: 2, arresting_officer: 'npc_police', idempotency_key: key() });
		expect(h.srv('srv_jail_release', { character_id: p.charId }).released).toBe(true);
		expect(h.fail('srv_jail_release', null, { character_id: p.charId })).toBe('record_not_found');
	});
});

describe('garage and licence passes', () => {
	// Number plates are random and unique; the harness normally fixes the random numbers.
	beforeAll(() => setRandom(Math.random));
	afterAll(() => setRandom(() => 0.5));

	const buyVehicle = (p: { userId: string; charId: string }) => {
		const shop = C.shops.shops.find((s) => s.items.some((i) => C.vehicles.vehicles.some((v) => v.id === i)))!;
		const v = C.vehicles.vehicles.find((x) => shop.items.indexOf(x.id) >= 0)!;
		const total = quoteAtShop(shop, v.id, 1).total;
		return { character_id: p.charId, shop_id: shop.id, item_id: v.id, quantity: 1, pay_from: 'bank', expected_total: total, idempotency_key: key() };
	};

	it('keeps fuel and damage for the owner only', () => {
		const p = h.player({ level: 30 });
		h.fund(p.charId, 50000000, 'bank');
		h.call('shop_buy', p.userId, buyVehicle(p));
		const id = h.call('inventory_list', p.userId, { character_id: p.charId }).vehicles[0].id;
		const ask = { character_id: p.charId, vehicle_id: id };
		expect(h.srv('srv_vehicle_documents', ask).condition).toEqual({});
		h.srv('srv_vehicle_save', { ...ask, condition: { fuel: 3.5 } });
		expect(h.srv('srv_vehicle_documents', ask).condition).toEqual({ fuel: 3.5 });
		expect(h.fail('srv_vehicle_save', null, { ...ask, character_id: h.player().charId, condition: {} })).toBe('vehicle_not_found');
	});

	it('limits vehicles to the garage slots, and VIP adds its extra ones', () => {
		const p = h.player({ level: 30 });
		h.fund(p.charId, 500000000, 'bank');
		for (let i = 0; i < C.economy.property.base_garage_slots; i++) h.call('shop_buy', p.userId, buyVehicle(p));
		const before = h.wallet(p.userId, p.charId);
		expect(h.fail('shop_buy', p.userId, buyVehicle(p))).toBe('garage_full');
		expect(h.wallet(p.userId, p.charId)).toEqual(before);
		const vip = C.store.vip[0];
		h.pg.query('INSERT INTO vip_status (user_id, sku, active_until_ms) VALUES ($1, $2, $3)', [p.userId, vip.sku, h.now + 1000]);
		expect(h.call('inventory_list', p.userId, { character_id: p.charId }).garage_slots).toBe(C.economy.property.base_garage_slots + vip.extra_garage_slots);
		h.call('shop_buy', p.userId, buyVehicle(p));
	});

	it('remembers a passed test until the fee is paid, and issues the licence once', () => {
		const p = h.player({ level: 5 });
		const me = { character_id: p.charId };
		expect(h.fail('srv_licence_collect', null, me)).toBe('nothing_due');
		expect(h.fail('srv_licence_grant', null, { ...me, licence_class: 'auto', kind: 'learner' })).toBe('insufficient_items');
		expect(h.call('account_export_data', p.userId, {}).export.licence_passes).toMatchObject([{ licence_class: 'auto', kind: 'learner' }]);
		h.fund(p.charId, 100000);
		const shop = C.shops.shops.find((s) => s.items.indexOf('doc_learner_licence') >= 0)!;
		const fee = C.prices.items.find((i) => i.id === 'doc_learner_licence')!.price!;
		h.call('shop_buy', p.userId, { ...me, shop_id: shop.id, item_id: 'doc_learner_licence', quantity: 1, pay_from: 'cash', expected_total: Math.round(fee * (1 + (shop.price_modifier_percent || 0) / 100)), idempotency_key: key() });
		expect(h.srv('srv_licence_collect', me)).toMatchObject({ licence_class: 'auto', kind: 'learner' });
		expect(h.fail('srv_licence_collect', null, me)).toBe('nothing_due');
	});
});

describe('property upkeep', () => {
	it('shows the owner, and takes tax and rent', () => {
		const p = h.player({ level: 40 });
		const flat = C.properties.flats[0];
		h.fund(p.charId, flat.price * 2, 'bank');
		h.call('property_buy_flat', p.userId, { character_id: p.charId, flat_id: flat.id, pay_from: 'bank', idempotency_key: key() });
		const shown = h.call('property_list', p.userId, { server_id: 'mumbai-1', character_id: p.charId }).flats.find((f: { id: string }) => f.id === flat.id);
		expect(shown.owner.character_id).toBe(p.charId);
		const payTax = () => ({ character_id: p.charId, idempotency_key: key() });
		h.advance(3 * C.economy.time.game_week_days * C.economy.time.real_seconds_per_game_day * 1000);
		expect(h.call('property_pay_tax', p.userId, payTax()).tax.amount).toBeGreaterThan(0);
		expect(h.fail('property_pay_tax', p.userId, payTax())).toBe('nothing_due');

		const tenant = h.player({ level: 20 });
		h.fund(tenant.charId, 100000, 'bank');
		const room = C.properties.rooms[1];
		const rented = h.call('property_rent_room', tenant.userId, { character_id: tenant.charId, room_id: room.id, pay_from: 'bank', idempotency_key: key() });
		const paid = h.call('property_pay_rent', tenant.userId, { character_id: tenant.charId, idempotency_key: key() });
		expect(paid.tenancy.paid_until_ms).toBeGreaterThan(rented.tenancy.paid_until_ms);
	});
});

describe('safety', () => {
	it('blocks and unblocks, attaches a replay clip, and delivers moderation events once', () => {
		const a = h.player();
		const b = h.player();
		h.call('block_player', a.userId, { target_user_id: b.userId });
		expect(h.call('block_list', a.userId).blocked).toEqual([b.userId]);
		h.call('unblock_player', a.userId, { target_user_id: b.userId });
		expect(h.call('block_list', a.userId).blocked).toEqual([]);

		h.call('report_player', a.userId, { target_user_id: b.userId, reason: 'random_killing' });
		const report = h.pg.query('SELECT id FROM reports WHERE target_user_id = $1', [b.userId]).rows[0] as { id: string };
		expect(h.srv('srv_report_clip', { report_id: report.id, clip_uri: 'clips/one.replay', chat_log: [{ text: 'hello' }] }).attached).toBe(true);

		const kick = (at: number) => h.pg.query("INSERT INTO moderation_events (user_id, kind, payload, created_ms) VALUES ($1, 'kick', '{\"reason\":\"spam\"}'::jsonb, $2)", [b.userId, at]);
		const poll = (userId: string) => h.srv('srv_moderation_poll', { user_ids: [userId] }).players[0];
		kick(h.now - 3600_000);
		expect(poll(b.userId).kick).toBe(false);
		kick(h.now);
		// A server without the player takes nothing away from the server that has them.
		expect(poll(a.userId).kick).toBe(false);
		expect(poll(b.userId)).toMatchObject({ kick: true, reason: 'spam', banned: false });
		expect(poll(b.userId).kick).toBe(false);
		h.pg.query('UPDATE account_profiles SET chat_muted_until_ms = $2, shadow_muted = true WHERE user_id = $1', [b.userId, h.now + 1000]);
		expect(poll(b.userId)).toMatchObject({ muted: true, shadow_muted: true });
		h.pg.query("INSERT INTO bans (user_id, until_ms, reason, created_ms) VALUES ($1, $2, 'cheating', $2)", [b.userId, h.now + 1000]);
		expect(poll(b.userId)).toMatchObject({ kick: true, banned: true, reason: 'cheating' });
		h.advance(2000);
		expect(poll(b.userId)).toMatchObject({ muted: false, banned: false, kick: false });
	});
});

describe('store and history reads', () => {
	it('reads the catalogue, the pass and waiting ad rewards', () => {
		const p = h.player();
		expect(h.call('store_catalog', p.userId).packs).toHaveLength(C.store.gold_packs.length);
		expect(h.call('pass_status', p.userId).pass).toMatchObject({ xp: 0, claimed: [] });
		expect(h.srv('srv_ad_rewards_pending', { character_id: p.charId }).rewards).toEqual([]);
	});

	it('reads history progress and the state of a session, for its party only', () => {
		const p = h.player({ level: 10 });
		expect(h.call('history_progress', p.userId)).toEqual({ badges: [], completed_missions: [], guide_licences: [] });
		const s = h.call('history_start_session', p.userId, { mission_id: 'quit_india_radio_1942', party_user_ids: [], return: { server_id: 'mumbai-1', x: 0, y: 0, z: 0, yaw: 0 } });
		expect(h.call('history_session_status', p.userId, { session_id: s.session_id })).toMatchObject({ status: 'ready', ticket: s.ticket });
		expect(h.fail('history_session_status', h.player().userId, { session_id: s.session_id })).toBe('not_in_session');
	});
});

describe('consent', () => {
	it('stores exactly what an adult chose', () => {
		const userId = key();
		const consents = { analytics: true, crash_reports: false, personalised_ads: true };
		h.call('account_bootstrap', userId, { birth_year: 1990, consent_version: 'v1', consents });
		expect(JSON.parse(h.pg.query('SELECT consents::text AS c FROM account_profiles WHERE user_id = $1', [userId]).rows[0].c as string)).toEqual(consents);
	});
});

describe('data retention', () => {
	it('deletes old chat, play time and closed reports, and keeps recent data and open reports', () => {
		const p = h.player();
		const day = 24 * 3600 * 1000;
		h.pg.query('CREATE TABLE IF NOT EXISTS message (id text PRIMARY KEY, create_time timestamptz NOT NULL)', []);
		h.pg.query("INSERT INTO message VALUES ('old', to_timestamp($1::float8 / 1000)), ('new', to_timestamp($2::float8 / 1000))", [h.now - 31 * day, h.now - day]);
		h.pg.query("INSERT INTO playtime_daily (user_id, day, seconds) VALUES ($1, '2020-01-01', 60)", [p.userId]);
		const report = (id: string, status: string, ageDays: number) =>
			h.pg.query("INSERT INTO reports (id, reporter_user_id, target_user_id, reason, clip_uri, status, created_ms) VALUES ($1, 'a', 'b', 'other', 'clips/x.json', $2, $3)", [id, status, h.now - ageDays * day]);
		report('ret_open', 'open', 400);
		report('ret_closed', 'dismissed', 400);
		report('ret_clip', 'actioned', 31);
		h.srv('srv_process_deletions');
		expect(h.pg.query('SELECT id FROM message', []).rows).toEqual([{ id: 'new' }]);
		expect(h.pg.query("SELECT day FROM playtime_daily WHERE user_id = $1 AND day = '2020-01-01'", [p.userId]).rows).toEqual([]);
		expect(h.pg.query("SELECT id, clip_uri FROM reports WHERE id LIKE 'ret_%' ORDER BY id", []).rows).toEqual([{ id: 'ret_clip', clip_uri: null }, { id: 'ret_open', clip_uri: 'clips/x.json' }]);
	});
});

describe('Play Integrity', () => {
	const good = (nonce: string) => ({
		requestDetails: { nonce, requestPackageName: PACKAGE },
		appIntegrity: { appRecognitionVerdict: 'PLAY_RECOGNIZED' },
		deviceIntegrity: { deviceRecognitionVerdict: ['MEETS_DEVICE_INTEGRITY'] },
	});
	const PACKAGE = 'in.example.dabdaba.test';
	const verdict = (userId: string) => h.pg.query('SELECT verdict, detail FROM integrity_checks WHERE user_id = $1', [userId]).rows[0];
	const answer = (payload: unknown, code = 200) => {
		h.nk.httpHandler = (url) => (url.includes('oauth2') ? { code: 200, headers: {}, body: '{"access_token":"t"}' } : { code, headers: {}, body: JSON.stringify({ tokenPayloadExternal: payload }) });
	};
	const before = { env: {} as Record<string, string>, handler: (() => ({ code: 500, headers: {}, body: '{}' })) as typeof h.nk.httpHandler };
	beforeAll(() => {
		before.env = h.env;
		before.handler = h.nk.httpHandler;
		h.env = { ...h.env, GOOGLE_PLAY_PACKAGE_NAME: PACKAGE, GOOGLE_IAP_CLIENT_EMAIL: 'robot@example.test', GOOGLE_IAP_PRIVATE_KEY: 'test-key' };
	});
	afterAll(() => {
		h.env = before.env;
		h.nk.httpHandler = before.handler;
	});

	it('records a genuine app, flags a copied token, and accepts each nonce once', () => {
		const p = h.player();
		const nonce = h.call('integrity_nonce', p.userId).nonce;
		answer(good(`${nonce}_unk`));
		expect(h.call('integrity_submit', p.userId, { token: 'x', age_status: 'unknown' }).checked).toBe(true);
		expect(verdict(p.userId)).toMatchObject({ verdict: 'genuine' });
		expect(h.fail('integrity_submit', p.userId, { token: 'x', age_status: 'unknown' })).toBe('nonce_expired');
		h.call('integrity_nonce', p.userId);
		expect(h.call('integrity_submit', p.userId, { token: 'x', age_status: 'unknown' }).checked).toBe(true);
		expect(verdict(p.userId)).toMatchObject({ verdict: 'suspicious', detail: 'nonce' });
	});

	it('turns voice on only when Google signed the adult answer', () => {
		const verified = (id: string) => h.pg.query('SELECT verified_adult AS v FROM account_profiles WHERE user_id = $1', [id]).rows[0].v;
		const p = h.player();
		// The token was signed for "unknown", so claiming "adult" beside it fails.
		answer(good(`${h.call('integrity_nonce', p.userId).nonce}_unk`));
		h.call('integrity_submit', p.userId, { token: 'x', age_status: 'adult' });
		expect([verified(p.userId), verdict(p.userId)?.detail]).toEqual([false, 'nonce']);
		// A modified app cannot vouch for itself either.
		answer({ ...good(`${h.call('integrity_nonce', p.userId).nonce}_a18`), appIntegrity: { appRecognitionVerdict: 'UNRECOGNIZED_VERSION' } });
		h.call('integrity_submit', p.userId, { token: 'x', age_status: 'adult' });
		expect(verified(p.userId)).toBe(false);
		answer(good(`${h.call('integrity_nonce', p.userId).nonce}_a18`));
		h.call('integrity_submit', p.userId, { token: 'x', age_status: 'adult' });
		expect(verified(p.userId)).toBe(true);
		expect(h.call('account_get_profile', p.userId).profile.voice_eligible).toBe(true);
	});

	it('blames nobody when Google cannot be reached', () => {
		const p = h.player();
		h.call('integrity_nonce', p.userId);
		answer({}, 503);
		expect(h.call('integrity_submit', p.userId, { token: 'x', age_status: 'unknown' }).checked).toBe(false);
		expect(verdict(p.userId)?.verdict ?? null).toBeNull();
	});
});
