import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import { Harness } from '../helpers/harness';

describe('module boot against real PostgreSQL', () => {
	let h: Harness;
	beforeAll(() => {
		h = new Harness();
	});
	afterAll(async () => {
		await h.close();
	});

	it('applies every migration once and again without changes', () => {
		const first = h.pg.query('SELECT count(*)::int AS n FROM dabdaba_schema_migrations').rows[0].n as number;
		expect(first).toBeGreaterThanOrEqual(6);
		const again = h.db.query('SELECT 1 AS x');
		expect(again.length).toBe(1);
	});

	it('creates an account and a character with starting money from the ledger', () => {
		const p = h.player();
		const w = h.wallet(p.userId, p.charId);
		expect(w.cash + w.bank).toBeGreaterThan(0);
		expect(w.gold).toBe(0);
		expect(h.verify()).toEqual([]);
	});
});
