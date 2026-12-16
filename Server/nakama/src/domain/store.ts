// Store rules (data/tables/store.json): the weekly featured rotation, season-pass tier rewards,
// what each Google Play SKU grants. Nothing is random at purchase time (no loot boxes): the
// rotation is a fixed shuffle of the catalogue keyed by the week number, the same for everyone.
import { C, Cosmetic, GoldPack, PassReward, goldPack, vipTier } from './content';

function mulberry32(seed: number): () => number {
	let a = seed >>> 0;
	return () => {
		a = (a + 0x6d2b79f5) | 0;
		let t = Math.imul(a ^ (a >>> 15), 1 | a);
		t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
		return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
	};
}

export function storeCosmetics(): Cosmetic[] {
	return C.store.cosmetics.filter((c) => c.store && c.gold > 0);
}

/** The featured (buyable) cosmetics for a rotation week. */
export function featuredFor(weekIndex: number): Cosmetic[] {
	const pool = storeCosmetics().slice();
	const rnd = mulberry32(weekIndex * 2654435761);
	for (let i = pool.length - 1; i > 0; i--) {
		const j = Math.floor(rnd() * (i + 1));
		const t = pool[i];
		pool[i] = pool[j];
		pool[j] = t;
	}
	return pool.slice(0, Math.min(C.store.rotation.featured_count, pool.length));
}

/**
 * Season-pass rewards. store.json `season_pass.rewards` lists them when designers add it; until
 * then the Gold-back totals are spread evenly: the free track every 10th tier, premium every 5th.
 */
export function passRewards(): PassReward[] {
	const sp = C.store.season_pass;
	if (Array.isArray(sp.rewards) && sp.rewards.length > 0) return sp.rewards;
	const out: PassReward[] = [];
	const spread = (track: 'free' | 'premium', step: number, total: number): void => {
		const tiers: number[] = [];
		for (let t = step; t <= sp.tiers; t += step) tiers.push(t);
		if (tiers.length === 0 || total <= 0) return;
		const each = Math.floor(total / tiers.length);
		tiers.forEach((tier, i) => {
			const gold = i === tiers.length - 1 ? total - each * (tiers.length - 1) : each;
			out.push({ tier, track, gold });
		});
	};
	spread('free', 10, sp.gold_back_total_free);
	spread('premium', 5, sp.gold_back_total_premium);
	return out;
}

export function passReward(tier: number, track: 'free' | 'premium'): PassReward | undefined {
	return passRewards().find((r) => r.tier === tier && r.track === track);
}

export function tierForXp(xp: number): number {
	const sp = C.store.season_pass;
	return Math.min(sp.tiers, Math.floor(xp / sp.xp_per_tier));
}

export type SkuKind = 'gold_pack' | 'season_pass' | 'vip' | 'starter_pack';

export function skuKind(sku: string): SkuKind | null {
	if (goldPack(sku)) return 'gold_pack';
	if (sku === C.store.season_pass.sku) return 'season_pass';
	if (vipTier(sku)) return 'vip';
	if (sku === C.store.starter_pack.sku) return 'starter_pack';
	return null;
}

/** Gold for a pack purchase: doubled on the account's first purchase of that pack (D-032). */
export function packGold(pack: GoldPack, previousPurchasesOfSku: number): number {
	return pack.first_purchase_double && previousPurchasesOfSku === 0 ? pack.gold * 2 : pack.gold;
}
