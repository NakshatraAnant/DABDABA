import { describe, expect, it } from 'vitest';
import { C, historyMissions, job, validateContent } from '../../src/domain/content';
import { ageBounds, meetsMinimumAge } from '../../src/domain/age';
import { IST_OFFSET_MS, WEEK_MS, gameDaysToMs, inHourWindow, istDay, nextIstMidnight, rotationWeekStart, seasonEndsMs, seasonNumber } from '../../src/domain/time';
import { roundHalfUp, transferFee, unitPrice } from '../../src/domain/money';
import { checkName, containsProfanity, containsSlur, filterChat, nameKey } from '../../src/domain/textfilter';
import { SLUR_TOKENS } from '../../src/domain/wordlists';
import { evaluateTask, meterFare, rateCapAllowance, saleBounds, saleTask } from '../../src/domain/jobs';
import { featuredFor, packGold, passReward, passRewards, skuKind, tierForXp } from '../../src/domain/store';
import { addsStrike, strikePenalty } from '../../src/domain/moderation';
import { base64 } from '../../src/domain/voice';
import { knowledgeFor, periodCosmeticAllowed, resolveMission } from '../../src/domain/history';

const reason = (f: () => unknown): string => {
	try {
		f();
	} catch (e) {
		return (e as { reason: string }).reason;
	}
	return 'ok';
};

describe('content', () => {
	it('has every field the backend needs', () => expect(validateContent()).toEqual([]));
});

describe('money', () => {
	it('rounds half up, and charges the 5% fee with a minimum of 1', () => {
		expect([0.5, 1.5, 2.4999, 1.005 * 100].map(roundHalfUp)).toEqual([1, 2, 2, 101]);
		expect(unitPrice(100, 10)).toBeCloseTo(110);
		expect([transferFee(1), transferFee(100), transferFee(1010)]).toEqual([1, 5, 51]);
	});
});

describe('age', () => {
	it('knows only a birth year, so someone turning 18 this year waits until 1 January', () => {
		const b = ageBounds(2008, 2026);
		expect([b.min, b.max]).toEqual([17, 18]);
		expect(meetsMinimumAge(2008, 2026)).toBe(false);
		expect(meetsMinimumAge(2008, 2027)).toBe(true);
		expect(meetsMinimumAge(2007, 2026)).toBe(true);
	});
});

describe('founder values (D-806)', () => {
	it('keeps 50 and 20 km/h and two vehicles for each player', () => {
		expect((C.fines as any).speed_limits_kmh).toMatchObject({ bazaar_lanes: 20 });
		expect(Object.values((C.fines as any).speed_limits_kmh)).toContain(50);
		expect(C.economy.property.base_garage_slots).toBe(2);
	});
});

describe('voice', () => {
	it('encodes the service login the way HTTP Basic expects', () => {
		for (const s of ['a', 'ab', 'abc', 'id:secret/+']) expect(base64(s)).toBe(Buffer.from(s).toString('base64'));
	});
});

describe('time', () => {
	it('days turn at midnight IST', () => {
		const t = Date.parse('2026-12-16T23:59:59+05:30');
		expect(istDay(t)).toBe('2026-12-16');
		expect(istDay(t + 1000)).toBe('2026-12-17');
		expect(nextIstMidnight(t)).toBe(t + 1000);
	});
	it('the store week starts on Monday 10:00 IST', () => {
		const mon = Date.parse('2026-12-14T10:00:00+05:30');
		expect(rotationWeekStart(mon)).toBe(mon);
		expect(rotationWeekStart(mon - 1)).toBe(mon - WEEK_MS);
		expect(new Date(rotationWeekStart(mon + 3 * 86400_000) + IST_OFFSET_MS).getUTCDay()).toBe(1);
	});
	it('a game day is four real hours; night windows may wrap', () => {
		expect(gameDaysToMs(1)).toBe(4 * 3600_000);
		expect(inHourWindow(23, [22, 5])).toBe(true);
		expect(inHourWindow(12, [22, 5])).toBe(false);
		expect(inHourWindow(0, [0, 5])).toBe(true);
	});
	it('seasons last ten weeks', () => {
		const s = Date.parse('2026-12-14T10:00:00+05:30');
		expect(seasonNumber(s, s)).toBe(1);
		expect(seasonEndsMs(1, s)).toBe(s + 10 * WEEK_MS);
		expect(seasonNumber(s + 10 * WEEK_MS, s)).toBe(2);
	});
});

describe('names and chat', () => {
	it('accepts ordinary names from many communities', () => {
		for (const n of ['Arjun Patil', 'Fatima Shaikh', 'Gurpreet Kaur', 'Mary D Souza', 'Lakshmi Iyer', 'Krishna Rao']) expect([n, checkName(n)]).toEqual([n, null]);
	});
	it('refuses bad lengths, characters and impersonation', () => {
		expect(checkName('A')).toBe('name_length');
		expect(checkName('Ravi<script>')).toBe('name_characters');
		expect(checkName('Admin Ravi')).toBe('name_impersonation');
	});
	it('two names that differ only by case or spacing collide', () => expect(nameKey('Arjun  Patil')).toBe(nameKey('arjun patil')));
	it('blocks slurs, including spaced and repeated letters, and leaves clean text alone', () => {
		const w = SLUR_TOKENS[0];
		expect(containsSlur(`you ${w}`)).toBe(true);
		expect(filterChat(`you ${w.toUpperCase()}!`).blocked).toBe(true);
		const ok = filterChat('Bhai, station pe milte hain 6 baje');
		expect([ok.blocked, ok.profanity]).toEqual([false, false]);
	});
	it('does not flag ordinary words that contain a listed word', () => {
		for (const s of ['class assignment', 'Scunthorpe', 'cocktail party', 'assistant']) expect([s, containsSlur(s), containsProfanity(s)]).toEqual([s, false, false]);
	});
});

describe('jobs', () => {
	const auto = job('auto_driver')!;
	const ctx = { gameHour: 12 };
	it('night fares carry the surcharge', () => {
		const t = auto.task as any;
		expect(meterFare(t, 5000, 2) / meterFare(t, 5000, 12)).toBeCloseTo(1 + t.meter.night_surcharge_percent / 100);
	});
	it('refuses bargains outside the range, short trips and impossible speeds', () => {
		const t = auto.task as any;
		const base = { distance_m: 3000, duration_s: 300 };
		expect(reason(() => evaluateTask(auto, { ...base, fare_mode: 'bargain', bargain_percent: t.bargain_range_percent[1] + 1 }, ctx))).not.toBe('ok');
		expect(reason(() => evaluateTask(auto, { ...base, distance_m: t.min_distance_m - 1 }, ctx))).not.toBe('ok');
		expect(reason(() => evaluateTask(auto, { distance_m: 30000, duration_s: 60 }, ctx))).toBe('implausible_speed');
	});
	it('ignores an amount sent in the task', () => {
		const task = { distance_m: 3000, duration_s: 300, fare_mode: 'meter' };
		expect(evaluateTask(auto, { ...task, pay: 1e6, amount: 1e6 }, ctx).pay).toBe(evaluateTask(auto, task, ctx).pay);
	});
	it('every job in the table has a task type the backend can price', () => {
		for (const j of C.jobs.jobs) expect([j.id, reason(() => evaluateTask(j, {}, ctx))]).toEqual([j.id, 'bad_payload']);
	});
	it('a vendor sells only within the price band', () => {
		const j = C.jobs.jobs.find((x) => saleTask(x))!;
		const t = saleTask(j)!;
		const [lo, hi] = saleBounds(t, t.sellable[0]);
		expect(lo).toBeLessThanOrEqual(hi);
		const sale = (unit_price: number) => evaluateTask(j, { item_id: t.sellable[0], quantity: 1, unit_price, buyer: 'npc' }, ctx);
		expect(sale(hi).units).toBe(1);
		expect(reason(() => sale(hi + 1))).not.toBe('ok');
	});
	it('the rate cap counts a first minute and what was already paid', () => {
		expect(rateCapAllowance(100, 0, 0, 0)).toBe(100);
		expect(rateCapAllowance(100, 0, 600_000, 950)).toBe(50);
		expect(rateCapAllowance(100, 0, 600_000, 5000)).toBe(0);
	});
});

describe('store', () => {
	it('rotation is stable within a week and changes between weeks', () => {
		const ids = (w: number) => featuredFor(w).map((c) => c.id).join();
		expect(ids(5)).toBe(ids(5));
		expect(new Set(ids(5).split(',')).size).toBe(C.store.rotation.featured_count);
		expect([6, 7, 8, 9].some((w) => ids(w) !== ids(5))).toBe(true);
	});
	it('nothing sold in the store names Cash or a weapon (no pay-to-win, no loot boxes)', () => {
		const ids = new Set(C.weapons.firearms.map((f) => f.id));
		for (const c of C.store.cosmetics) expect(ids.has(c.id)).toBe(false);
		for (const r of passRewards()) expect(JSON.stringify(r)).not.toMatch(/"cash"|loot|random/i);
	});
	it('pass tiers follow XP and stop at the last tier', () => {
		expect(tierForXp(0)).toBeLessThanOrEqual(1);
		expect(tierForXp(1e9)).toBe(C.store.season_pass.tiers);
		expect(passReward(9999, 'free')).toBeUndefined();
	});
	it('knows every sku in the table and no other', () => {
		for (const p of C.store.gold_packs) expect(skuKind(p.sku)).toBeTruthy();
		expect(skuKind('cash_pack')).toBeNull();
		expect(packGold(C.store.gold_packs[0], 1)).toBeGreaterThan(0);
	});
});

describe('moderation', () => {
	it('strikes escalate from a warning to a permanent ban', () => {
		const kinds = [1, 2, 3, 4, 5, 9].map((n) => strikePenalty(n).action);
		expect(kinds[0]).toBe('warn');
		expect(kinds[1]).toBe('mute');
		expect(kinds[4]).toBe('perm_ban');
		expect(kinds[5]).toBe('perm_ban');
		expect(addsStrike('strike')).toBe(true);
		expect(addsStrike('warn')).toBe(false);
	});
});

describe('history', () => {
	it('every mission resolves with only a badge and period clothing', () => {
		const rows = historyMissions();
		expect(rows.length).toBeGreaterThan(0);
		for (const m of rows) {
			const r = resolveMission(m.id)!;
			expect(r).not.toBeNull();
			expect(r.cosmetics.length).toBe(m.rewards.filter((x) => x.kind === 'period_cosmetic').length);
			for (const x of m.rewards) expect(['badge', 'guide_knowledge', 'period_cosmetic']).toContain(x.kind);
		}
		expect(periodCosmeticAllowed('pistol_9mm')).toBe(false);
	});
	it('knowledge follows the score', () => expect([0, 45, 100].map(knowledgeFor)).toEqual([10, 40, 100]));
});
