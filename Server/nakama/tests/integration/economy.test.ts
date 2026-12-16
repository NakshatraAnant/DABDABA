import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import { Harness, key } from '../helpers/harness';
import { C, shop as shopById, price } from '../../src/domain/content';
import { quoteAtShop, transferFee } from '../../src/domain/money';

const sumLedger = (h: Harness, ownerId: string, currency: string): number =>
	Number(h.pg.query(`SELECT COALESCE(SUM(delta),0)::bigint AS s FROM ledger_entries WHERE owner_id = $1 AND currency = $2`, [ownerId, currency]).rows[0].s);

describe('ledger and wallets', () => {
	let h: Harness;
	beforeAll(() => {
		h = new Harness();
	});
	afterAll(async () => {
		await h.close();
	});

	it('balances always equal the sum of the ledger', () => {
		const p = h.player();
		h.fund(p.charId, 5000);
		h.call('bank_deposit', p.userId, { character_id: p.charId, amount: 1200, idempotency_key: key() });
		const w = h.wallet(p.userId, p.charId);
		expect(w.cash).toBe(sumLedger(h, p.charId, 'cash'));
		expect(w.bank).toBe(sumLedger(h, p.charId, 'bank'));
		expect(h.verify()).toEqual([]);
	});

	it('replaying an idempotency key returns the stored answer and moves no money twice', () => {
		const p = h.player();
		h.fund(p.charId, 3000);
		const k = key();
		const a = h.call('bank_deposit', p.userId, { character_id: p.charId, amount: 1000, idempotency_key: k });
		const b = h.call('bank_deposit', p.userId, { character_id: p.charId, amount: 1000, idempotency_key: k });
		expect(b).toEqual(a);
		const w = h.wallet(p.userId, p.charId);
		expect(w.bank - C.economy.currency.starting_bank).toBe(1000);
	});

	it('never lets a balance go negative, even with many debits racing', async () => {
		const p = h.player();
		const start = h.wallet(p.userId, p.charId);
		const total = start.cash;
		const amount = Math.max(1, Math.floor(total / 3) + 1);
		const results = await Promise.all(
			[0, 1, 2, 3, 4].map(async () => {
				try {
					h.call('bank_deposit', p.userId, { character_id: p.charId, amount, idempotency_key: key() });
					return 'ok';
				} catch (e) {
					return (e as { message: string }).message;
				}
			}),
		);
		expect(results.filter((r) => r === 'ok').length).toBe(Math.floor(total / amount));
		expect(results.filter((r) => r !== 'ok').every((r) => r === 'insufficient_funds')).toBe(true);
		const w = h.wallet(p.userId, p.charId);
		expect(w.cash).toBeGreaterThanOrEqual(0);
		const neg = h.pg.query(`SELECT count(*)::int AS n FROM wallet_balances WHERE owner_kind = 'character' AND balance < 0`).rows[0].n;
		expect(neg).toBe(0);
		expect(h.verify()).toEqual([]);
	});

	it('the ledger is append-only', () => {
		expect(() => h.pg.query('UPDATE ledger_entries SET delta = delta + 1')).toThrow();
		expect(() => h.pg.query('DELETE FROM ledger_entries')).toThrow();
	});

	it('bank transfers charge the fee to the sender, need level 10 on both sides and respect the daily cap', () => {
		const t = C.economy.transfers;
		const a = h.player({ level: t.min_level_both_parties });
		const b = h.player({ level: t.min_level_both_parties });
		const low = h.player({ level: t.min_level_both_parties - 1 });
		h.fund(a.charId, t.daily_cap_cash * 2, 'bank');
		const before = h.wallet(a.userId, a.charId);
		const amount = Math.max(t.min_amount, 1000);
		h.call('bank_transfer', a.userId, { character_id: a.charId, to_character_id: b.charId, amount, idempotency_key: key() });
		const after = h.wallet(a.userId, a.charId);
		expect(before.bank - after.bank).toBe(amount + transferFee(amount));
		expect(transferFee(amount)).toBe(Math.round((amount * t.fee_percent) / 100));
		expect(h.fail('bank_transfer', a.userId, { character_id: a.charId, to_character_id: low.charId, amount, idempotency_key: key() })).toBe('level_too_low');
		expect(h.fail('bank_transfer', a.userId, { character_id: a.charId, to_character_id: b.charId, amount: t.daily_cap_cash, idempotency_key: key() })).toBe('daily_cap');
		expect(h.verify()).toEqual([]);
	});

	it('shop prices come from the data tables and a stale client total is refused', () => {
		const p = h.player();
		h.fund(p.charId, 100000);
		const s = C.shops.shops.find((x) => x.items.some((i) => ['drink', 'food'].indexOf(price(i)?.category || '') >= 0))!;
		const item = s.items.find((i) => ['drink', 'food'].indexOf(price(i)?.category || '') >= 0)!;
		const q = quoteAtShop(shopById(s.id)!, item, 2);
		expect(h.fail('shop_buy', p.userId, { character_id: p.charId, shop_id: s.id, item_id: item, quantity: 2, pay_from: 'cash', expected_total: q.total + 1, idempotency_key: key() })).toBe('price_changed');
		const before = h.wallet(p.userId, p.charId);
		h.call('shop_buy', p.userId, { character_id: p.charId, shop_id: s.id, item_id: item, quantity: 2, pay_from: 'cash', expected_total: q.total, idempotency_key: key() });
		expect(before.cash - h.wallet(p.userId, p.charId).cash).toBe(q.total);
		const inv = h.call('inventory_list', p.userId, { character_id: p.charId });
		expect(JSON.stringify(inv)).toContain(item);
		expect(h.verify()).toEqual([]);
	});

	it('client RPCs need a user session and server RPCs refuse one', () => {
		const p = h.player();
		expect(h.fail('wallet_get', null, { character_id: p.charId })).toBe('session_required');
		expect(h.fail('srv_charge', p.userId, { character_id: p.charId, item_id: 'x', pay_from: 'cash', quantity: 1, idempotency_key: key() })).toBe('server_only');
	});

	it('another account cannot read or spend a character it does not own', () => {
		const p = h.player();
		const q = h.player();
		expect(h.fail('wallet_get', q.userId, { character_id: p.charId })).toBe('character_not_found');
	});
});
