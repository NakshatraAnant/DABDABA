// Store and monetisation (docs/01 "Monetization design", store.json): Gold packs (first purchase of
// each pack doubled), weekly cosmetic rotation (Monday 10:00 IST), season pass, VIP daily Gold,
// starter pack (after 60 minutes of play, once), rewarded ads (5 a day, each impression once),
// Google Play receipt validation and refunds that revoke. Gold never converts to Cash.
import { Call, clientRpc, serverRpc } from '../handler';
import { Db, json, num, one, str } from '../db';
import { DabdabaError, fail } from '../errors';
import { Payload, optId, reqEnum, reqId, reqIdempotencyKey, reqInt, reqString, reqUuid } from '../validate';
import { Action, Entry, SYS, balanceOf, post, goldEntry, mintCash, runIdempotent, scopedKey, sysEntry } from '../ledger';
import { getProfile, requireOwnCharacter, requireProfile } from '../repo';
import { C, adReward, cosmetic, goldPack, vipTier } from '../domain/content';
import { featuredFor, packGold, passReward, passRewards, skuKind, tierForXp } from '../domain/store';
import { istDay, rotationWeekIndex, rotationWeekStart, WEEK_MS, nextIstMidnight } from '../domain/time';
import { currentSeason, passXpAction } from '../season';
import { base64UrlDecode, utf8Decode } from '../domain/crypto';
import { makeLog } from '../log';
import { nkDb } from '../db';
import { nowMs } from '../clock';
import { ownPageAction } from './campaign';
import { walletAfter } from './wallet';

function goldOf(db: Db, userId: string): number {
	return balanceOf(db, 'account', userId, 'gold');
}

/**
 * Gold granted to an account. If an earlier refund left a Gold debt (the refunded Gold was already
 * spent), new Gold pays that debt first; the debt part is simply not minted.
 */
export function goldGrant(db: Db, userId: string, amount: number): { entries: Entry[]; actions: Action[]; credited: number; settled: number } {
	const p = getProfile(db, userId);
	const debt = p ? p.gold_debt : 0;
	const settled = Math.min(debt, amount);
	const credited = amount - settled;
	const entries: Entry[] = credited > 0 ? [sysEntry(SYS.GOLD_MINT, 'gold', -credited), goldEntry(userId, credited)] : [];
	const actions: Action[] =
		settled > 0
			? [
					{
						sql: `UPDATE account_profiles SET gold_debt = gold_debt - ($1->>'settled')::bigint WHERE user_id = $1->>'user_id' AND gold_debt >= ($1->>'settled')::bigint`,
						args: { user_id: userId, settled },
						min_rows: 1,
						reason: 'conflict',
					},
				]
			: [];
	return { entries, actions, credited, settled };
}

function cosmeticGrantAction(userId: string, cosmeticId: string, source: string, now: number): Action {
	return {
		sql: `INSERT INTO cosmetics_owned (user_id, cosmetic_id, source, created_ms) VALUES ($1->>'user_id', $1->>'cosmetic_id', $1->>'source', ($1->>'now')::bigint)
			ON CONFLICT (user_id, cosmetic_id) DO UPDATE SET revoked = false, source = EXCLUDED.source`,
		args: { user_id: userId, cosmetic_id: cosmeticId, source, now },
	};
}

function owned(db: Db, userId: string): string[] {
	return db.query('SELECT cosmetic_id FROM cosmetics_owned WHERE user_id = $1 AND NOT revoked ORDER BY cosmetic_id', [userId]).map((r) => str(r, 'cosmetic_id'));
}

function grantedCount(db: Db, userId: string, sku: string): number {
	return num(one(db, 'SELECT count(*)::int AS n FROM purchases WHERE user_id = $1 AND sku = $2', [userId, sku]), 'n');
}

function vipActive(db: Db, userId: string, now: number): { sku: string; until: number } | null {
	const r = one(db, 'SELECT sku, active_until_ms FROM vip_status WHERE user_id = $1 AND active_until_ms > $2', [userId, now]);
	return r ? { sku: str(r, 'sku'), until: num(r, 'active_until_ms') } : null;
}

function passRow(call: Call): { season: number; ends_ms: number; xp: number; premium: boolean } {
	const s = currentSeason(call.env, call.now);
	const r = one(call.db, 'SELECT xp, premium FROM season_pass WHERE user_id = $1 AND season = $2', [call.userId, s.season]);
	return { season: s.season, ends_ms: s.ends_ms, xp: num(r, 'xp'), premium: r ? r['premium'] === true : false };
}

function starterEligible(call: Call): boolean {
	const p = getProfile(call.db, call.userId);
	if (!p) return false;
	if (p.total_playtime_s < C.store.starter_pack.min_playtime_minutes * 60) return false;
	return one(call.db, 'SELECT 1 AS s FROM starter_packs WHERE user_id = $1', [call.userId]) === null;
}

function catalog(call: Call): { [k: string]: unknown } {
	const mine = owned(call.db, call.userId);
	const week = rotationWeekIndex(call.now);
	const pass = passRow(call);
	const vip = vipActive(call.db, call.userId, call.now);
	return {
		packs: C.store.gold_packs.map((p) => ({
			sku: p.sku,
			price_inr: p.price_inr,
			gold: p.gold,
			first_purchase_bonus: p.first_purchase_double && grantedCount(call.db, call.userId, p.sku) === 0 ? p.gold : 0,
		})),
		cosmetics: featuredFor(week).map((c) => ({ id: c.id, kind: c.kind, name: c.name, gold: c.gold, collection: c.collection || null, owned: mine.indexOf(c.id) >= 0 })),
		owned: mine,
		rotation: { started_ms: rotationWeekStart(call.now), ends_ms: rotationWeekStart(call.now) + WEEK_MS },
		pass: { sku: C.store.season_pass.sku, price_inr: C.store.season_pass.price_inr, season: pass.season, ends_ms: pass.ends_ms, premium: pass.premium, tiers: C.store.season_pass.tiers },
		vip: {
			tiers: C.store.vip.map((v) => ({ sku: v.sku, price_inr: v.price_inr, days: v.days, daily_gold: v.daily_gold })),
			active: vip ? { sku: vip.sku, until_ms: vip.until } : null,
		},
		starter_pack_offer: starterEligible(call)
			? { sku: C.store.starter_pack.sku, price_inr: C.store.starter_pack.price_inr, contents: C.store.starter_pack.contents }
			: null,
		gold: goldOf(call.db, call.userId),
	};
}

function buyCosmetic(call: Call, req: Payload): { [k: string]: unknown } {
	requireProfile(call.db, call.userId);
	const id = reqId(req, 'cosmetic_id');
	const key = scopedKey(call.userId, 'store_buy_cosmetic', reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const c = cosmetic(id);
			if (!c || !c.store) return fail('cosmetic_not_found');
			if (!featuredFor(rotationWeekIndex(call.now)).some((f) => f.id === id)) fail('not_in_rotation');
			if (owned(call.db, call.userId).indexOf(id) >= 0) fail('already_owned');
			return {
				reason: 'cosmetic_buy',
				ref: { user_id: call.userId, cosmetic_id: id, gold: c.gold },
				actions: [{ ...cosmeticGrantAction(call.userId, id, 'store', call.now), sql: cosmeticGrantAction(call.userId, id, 'store', call.now).sql.replace(/ON CONFLICT[\s\S]*$/, ''), conflict: 'already_owned' }],
				entries: [goldEntry(call.userId, -c.gold), sysEntry(SYS.GOLD_SINK, 'gold', c.gold)],
			};
		},
		(r) => {
			const b = r.balances.find((x) => x.owner_kind === 'account' && x.owner_id === call.userId);
			return { gold: b ? b.balance : goldOf(call.db, call.userId), owned: owned(call.db, call.userId) };
		},
	);
}

/** What a SKU grants, planned as ledger parts (validated purchase in hand). */
function planGrant(call: Call, sku: string, purchaseId: string): { entries: Entry[]; actions: Action[]; granted: { [k: string]: unknown } } {
	const kind = skuKind(sku);
	const userId = call.userId;
	if (kind === 'gold_pack') {
		const pack = goldPack(sku)!;
		const gold = packGold(pack, grantedCount(call.db, userId, sku));
		const g = goldGrant(call.db, userId, gold);
		return { entries: g.entries, actions: g.actions, granted: { gold, gold_credited: g.credited, debt_settled: g.settled } };
	}
	if (kind === 'season_pass') {
		const s = currentSeason(call.env, call.now);
		return {
			entries: [],
			actions: [
				{
					sql: `INSERT INTO season_pass (user_id, season, premium, xp) VALUES ($1->>'user_id', ($1->>'season')::int, true, 0)
						ON CONFLICT (user_id, season) DO UPDATE SET premium = true`,
					args: { user_id: userId, season: s.season },
				},
			],
			granted: { season_pass: s.season },
		};
	}
	if (kind === 'vip') {
		const tier = vipTier(sku)!;
		const add = tier.days * 86400000;
		return {
			entries: [],
			actions: [
				{
					sql: `INSERT INTO vip_status (user_id, sku, active_until_ms) VALUES ($1->>'user_id', $1->>'sku', ($1->>'now')::bigint + ($1->>'add')::bigint)
						ON CONFLICT (user_id) DO UPDATE SET sku = EXCLUDED.sku,
							active_until_ms = greatest(vip_status.active_until_ms, ($1->>'now')::bigint) + ($1->>'add')::bigint`,
					args: { user_id: userId, sku, now: call.now, add },
				},
			],
			granted: { vip: sku, days: tier.days },
		};
	}
	if (kind === 'starter_pack') {
		const sp = C.store.starter_pack;
		const g = goldGrant(call.db, userId, sp.contents.gold);
		const actions: Action[] = ([
			{
				sql: `INSERT INTO starter_packs (user_id, purchase_id, created_ms) VALUES ($1->>'user_id', $1->>'purchase_id', ($1->>'now')::bigint)`,
				args: { user_id: userId, purchase_id: purchaseId, now: call.now },
				conflict: 'already_owned',
			},
		] as Action[]).concat(g.actions);
		for (const cid of sp.contents.cosmetics) actions.push(cosmeticGrantAction(userId, cid, 'starter_pack', call.now));
		return { entries: g.entries, actions, granted: { gold: sp.contents.gold, gold_credited: g.credited, cosmetics: sp.contents.cosmetics } };
	}
	return fail('sku_unknown');
}

function googleOverrides(env: { [k: string]: string }): nkruntime.PurchaseValidationOverridesGoogle | undefined {
	const raw = env['GOOGLE_PLAY_SERVICE_ACCOUNT_JSON'];
	if (!raw) return undefined;
	try {
		const sa = JSON.parse(raw) as { client_email?: string; private_key?: string };
		if (sa.client_email && sa.private_key) return { clientEmail: sa.client_email, privateKey: sa.private_key };
	} catch (_e) {
		return undefined;
	}
	return undefined;
}

/**
 * Google's own purchase token from whatever the client sent: the bare token, Google's receipt JSON, or
 * Unreal's envelope ({ receiptData: base64 receipt, signature }). Purchases are recorded under this
 * token and never under the client's text, because one receipt can be written in endless ways and each
 * would otherwise look like a new purchase. Returns null when the receipt is malformed or not for
 * this app and product.
 */
export function googlePurchaseToken(sent: string, sku: string, packageName: string): string | null {
	let token: unknown = sent;
	if (sent.charAt(0) === '{') {
		try {
			let receipt = JSON.parse(sent) as { [k: string]: unknown };
			if (typeof receipt['receiptData'] === 'string') {
				const bytes = base64UrlDecode(receipt['receiptData']);
				if (!bytes) return null;
				receipt = JSON.parse(utf8Decode(bytes)) as { [k: string]: unknown };
			}
			if (!receipt || receipt['packageName'] !== packageName || receipt['productId'] !== sku) return null;
			token = receipt['purchaseToken'];
		} catch (_e) {
			return null;
		}
	}
	return typeof token === 'string' && /^[A-Za-z0-9._-]+$/.test(token) ? token : null;
}

function iapValidate(call: Call, req: Payload): { [k: string]: unknown } {
	requireProfile(call.db, call.userId);
	const sku = reqId(req, 'sku');
	const sent = reqString(req, 'purchase_token', 4096);
	const characterId = optId(req, 'character_id');
	if (characterId) requireOwnCharacter(call.db, call.userId, characterId);
	const kind = skuKind(sku);
	if (!kind) fail('sku_unknown');
	const packageName = call.env['GOOGLE_PLAY_PACKAGE_NAME'] || '';
	if (!packageName) fail('purchase_invalid', 'GOOGLE_PLAY_PACKAGE_NAME is not set');
	const token = googlePurchaseToken(sent, sku, packageName);
	if (!token) return fail('purchase_invalid', 'malformed receipt');
	const existing = one(call.db, 'SELECT id, user_id, status, granted::text AS granted FROM purchases WHERE purchase_token = $1', [token]);
	if (existing) {
		if (str(existing, 'user_id') !== call.userId) fail('purchase_other_user');
		if (str(existing, 'status') === 'refunded') fail('purchase_refunded');
		return { granted: json(existing, 'granted', {}), duplicate: true, gold: goldOf(call.db, call.userId) };
	}
	let validated: nkruntime.ValidatedPurchase | undefined;
	try {
		const res = call.nk.purchaseValidateGoogle(call.userId, JSON.stringify({ packageName, productId: sku, purchaseToken: token }), true, googleOverrides(call.env));
		validated = res && res.validatedPurchases ? res.validatedPurchases[0] : undefined;
	} catch (err) {
		call.log.warn('iap_validation_failed', { sku, detail: err instanceof Error ? err.message : String(err) });
		fail('purchase_invalid');
	}
	if (!validated || validated.productId !== sku) fail('purchase_invalid', 'product mismatch');
	if (validated.refundTime && validated.refundTime > 0) fail('purchase_refunded');
	const purchaseId = call.nk.uuidv4();
	return runIdempotent(
		call.db,
		call.now,
		`iap:${token}`,
		() => {
			const g = planGrant(call, sku, purchaseId);
			const actions: Action[] = ([
				{
					sql: `INSERT INTO purchases (id, user_id, sku, purchase_token, transaction_id, character_id, granted, status, created_ms)
						VALUES ($1->>'id', $1->>'user_id', $1->>'sku', $1->>'token', nullif($1->>'tx', ''), nullif($1->>'character_id', ''), $1->'granted', 'granted', ($1->>'now')::bigint)`,
					args: { id: purchaseId, user_id: call.userId, sku, token, tx: validated!.transactionId || '', character_id: characterId || '', granted: g.granted, now: call.now },
					conflict: 'already_owned',
				},
			] as Action[]).concat(g.actions);
			return { reason: `iap:${sku}`, ref: { user_id: call.userId, sku, purchase_id: purchaseId }, entries: g.entries, actions, result: { granted: g.granted } };
		},
		(r) => {
			const b = r.balances.find((x) => x.owner_kind === 'account' && x.owner_id === call.userId);
			return { granted: r.result['granted'], gold: b ? b.balance : goldOf(call.db, call.userId) };
		},
	);
}

/**
 * Revokes a refunded purchase: Gold back out (what is already spent becomes a Gold debt paid from
 * future Gold), pass premium off, VIP days removed, starter cosmetics revoked.
 */
export function revokePurchase(db: Db, tokenOrTx: string, now: number): { revoked: boolean; purchase_id?: string } {
	const p = one(
		db,
		"SELECT id, user_id, sku, status, granted::text AS granted, created_ms FROM purchases WHERE purchase_token = $1 OR transaction_id = $1 LIMIT 1",
		[tokenOrTx],
	);
	if (!p || str(p, 'status') !== 'granted') return { revoked: false };
	const id = str(p, 'id');
	const userId = str(p, 'user_id');
	const sku = str(p, 'sku');
	const granted = json<{ [k: string]: unknown }>(p, 'granted', {});
	const entries: Entry[] = [];
	const actions: Action[] = [
		{
			sql: `UPDATE purchases SET status = 'refunded', refunded_ms = ($1->>'now')::bigint WHERE id = $1->>'id' AND status = 'granted'`,
			args: { id, now },
			min_rows: 1,
			reason: 'purchase_refunded',
		},
	];
	const gold = typeof granted['gold_credited'] === 'number' ? (granted['gold_credited'] as number) : 0;
	if (gold > 0) {
		const have = balanceOf(db, 'account', userId, 'gold');
		const take = Math.min(have, gold);
		if (take > 0) entries.push(goldEntry(userId, -take), sysEntry(SYS.GOLD_MINT, 'gold', take));
		if (gold - take > 0) {
			actions.push({
				sql: `UPDATE account_profiles SET gold_debt = gold_debt + ($1->>'debt')::bigint WHERE user_id = $1->>'user_id'`,
				args: { user_id: userId, debt: gold - take },
			});
		}
	}
	const kind = skuKind(sku);
	if (kind === 'season_pass' && typeof granted['season_pass'] === 'number') {
		actions.push({ sql: `UPDATE season_pass SET premium = false WHERE user_id = $1->>'user_id' AND season = ($1->>'season')::int`, args: { user_id: userId, season: granted['season_pass'] } });
	}
	if (kind === 'vip') {
		const tier = vipTier(sku);
		const days = tier ? tier.days : 0;
		actions.push({
			sql: `UPDATE vip_status SET active_until_ms = greatest(($1->>'now')::bigint, active_until_ms - ($1->>'remove')::bigint) WHERE user_id = $1->>'user_id'`,
			args: { user_id: userId, now, remove: days * 86400000 },
		});
	}
	if (kind === 'starter_pack') {
		actions.push({
			sql: `UPDATE cosmetics_owned SET revoked = true WHERE user_id = $1->>'user_id' AND source = 'starter_pack'`,
			args: { user_id: userId },
		});
	}
	try {
		post(db, now, `refund:${id}`, { reason: `refund:${sku}`, ref: { purchase_id: id, user_id: userId }, entries, actions });
	} catch (err) {
		if (err instanceof DabdabaError && err.reason === 'purchase_refunded') return { revoked: false };
		throw err;
	}
	return { revoked: true, purchase_id: id };
}

function iapRefund(call: Call, req: Payload): { [k: string]: unknown } {
	const token = reqString(req, 'purchase_token', 4096);
	return revokePurchase(call.db, token, call.now);
}

function passStatus(call: Call): { [k: string]: unknown } {
	const p = passRow(call);
	const claimed = call.db
		.query('SELECT tier, track FROM pass_claims WHERE user_id = $1 AND season = $2 ORDER BY tier, track', [call.userId, p.season])
		.map((r) => ({ tier: num(r, 'tier'), track: str(r, 'track') }));
	return {
		pass: {
			season: p.season,
			ends_ms: p.ends_ms,
			xp: p.xp,
			tier: tierForXp(p.xp),
			xp_per_tier: C.store.season_pass.xp_per_tier,
			tiers: C.store.season_pass.tiers,
			premium: p.premium,
			claimed,
			rewards: passRewards(),
		},
	};
}

function passClaim(call: Call, req: Payload): { [k: string]: unknown } {
	requireProfile(call.db, call.userId);
	const tier = reqInt(req, 'tier', 1, C.store.season_pass.tiers);
	const track = reqEnum(req, 'track', ['free', 'premium'] as const);
	const p = passRow(call);
	const key = `pass_claim:${call.userId}:${p.season}:${tier}:${track}`;
	runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			if (tierForXp(p.xp) < tier) fail('tier_locked');
			if (track === 'premium' && !p.premium) fail('pass_not_owned');
			const reward = passReward(tier, track);
			if (!reward) fail('reward_unknown', 'no reward at this tier');
			const g = reward.gold ? goldGrant(call.db, call.userId, reward.gold) : { entries: [], actions: [] as Action[] };
			const actions: Action[] = ([
				{
					sql: `INSERT INTO pass_claims (user_id, season, tier, track, created_ms) VALUES ($1->>'user_id', ($1->>'season')::int, ($1->>'tier')::int, $1->>'track', ($1->>'now')::bigint)`,
					args: { user_id: call.userId, season: p.season, tier, track, now: call.now },
					conflict: 'already_claimed',
				},
			] as Action[]).concat(g.actions);
			if (reward.cosmetic && cosmetic(reward.cosmetic)) actions.push(cosmeticGrantAction(call.userId, reward.cosmetic, 'season_pass', call.now));
			// The last tier is the season title.
			if (tier === C.store.season_pass.tiers) actions.push(ownPageAction(call.userId, 'first_season_title', call.now));
			return { reason: 'pass_claim', ref: { user_id: call.userId, season: p.season, tier, track }, entries: g.entries, actions };
		},
		() => ({}),
	);
	return passStatus(call);
}

function vipDaily(call: Call): { [k: string]: unknown } {
	requireProfile(call.db, call.userId);
	const day = istDay(call.now);
	const out = runIdempotent(
		call.db,
		call.now,
		`vip_daily:${call.userId}:${day}`,
		() => {
			const v = vipActive(call.db, call.userId, call.now);
			if (!v) return fail('vip_inactive');
			const tier = vipTier(v.sku);
			const amount = tier ? tier.daily_gold : 0;
			const g = goldGrant(call.db, call.userId, amount);
			return {
				reason: 'vip_daily',
				ref: { user_id: call.userId, day, sku: v.sku },
				actions: ([
					{
						sql: `INSERT INTO vip_daily_claims (user_id, day, gold, created_ms) VALUES ($1->>'user_id', $1->>'day', ($1->>'gold')::int, ($1->>'now')::bigint)`,
						args: { user_id: call.userId, day, gold: amount, now: call.now },
						conflict: 'already_claimed',
					},
				] as Action[]).concat(g.actions),
				entries: g.entries,
				result: { daily_gold: amount },
			};
		},
		(r) => {
			const b = r.balances.find((x) => x.owner_kind === 'account' && x.owner_id === call.userId);
			return { gold: b ? b.balance : goldOf(call.db, call.userId), claimed: r.result['daily_gold'], next_claim_ms: nextIstMidnight(call.now) };
		},
	);
	return out;
}

/** Rewarded ads are off at launch (D-805). This is the server's own switch, because a modified client could flip remote config. */
export function rewardedAdsOn(env: { [k: string]: string }): boolean {
	return env['DABDABA_REWARDED_ADS'] === 'on';
}

function adsClaim(call: Call, req: Payload): { [k: string]: unknown } {
	if (!rewardedAdsOn(call.env)) fail('ads_disabled');
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const rewardId = reqId(req, 'reward_id');
	const adUnit = reqString(req, 'ad_unit', 128);
	const impression = reqString(req, 'ad_impression_id', 200);
	const reward = adReward(rewardId);
	if (!reward) return fail('reward_unknown');
	const day = istDay(call.now);
	return runIdempotent(
		call.db,
		call.now,
		scopedKey(call.userId, 'ads_claim_reward', impression),
		() => {
			if (one(call.db, 'SELECT 1 AS u FROM ad_claims WHERE impression_id = $1', [impression])) fail('ad_impression_used');
			const today = num(one(call.db, 'SELECT count(*)::int AS n FROM ad_claims WHERE user_id = $1 AND day = $2', [call.userId, day]), 'n');
			if (today >= C.store.rewarded_ads.daily_max) fail('ad_daily_limit');
			const actions: Action[] = [];
			let entries: Entry[] = [];
			let value: { [k: string]: unknown } = {};
			let applied = false;
			if (rewardId === 'double_tips') {
				const s = one(call.db, 'SELECT id, tips_total FROM job_shifts WHERE character_id = $1 AND tips_total > 0 AND NOT tips_doubled ORDER BY last_task_ms DESC LIMIT 1', [c.id]);
				if (!s) return fail('nothing_to_double');
				const amount = Math.min(num(s, 'tips_total'), reward.max_value_cash || 0);
				if (amount <= 0) return fail('nothing_to_double');
				entries = mintCash(c.id, amount);
				actions.push({ sql: `UPDATE job_shifts SET tips_doubled = true WHERE id = $1->>'id' AND NOT tips_doubled`, args: { id: str(s, 'id') }, min_rows: 1, reason: 'nothing_to_double' });
				value = { cash: amount, shift_id: str(s, 'id') };
				applied = true;
			} else if (rewardId === 'skip_jail_minute') {
				const rec = one(call.db, "SELECT id, jail_minutes, jail_minutes_skipped FROM criminal_records WHERE character_id = $1 AND status = 'open' ORDER BY created_ms DESC LIMIT 1", [c.id]);
				if (!rec) return fail('not_in_jail');
				const max = Math.min(reward.max_per_sentence || 1, num(rec, 'jail_minutes'));
				if (num(rec, 'jail_minutes_skipped') >= max) fail('already_claimed');
				actions.push({
					sql: `UPDATE criminal_records SET jail_minutes_skipped = jail_minutes_skipped + 1 WHERE id = $1->>'id' AND jail_minutes_skipped < ($1->>'max')::int`,
					args: { id: str(rec, 'id'), max },
					min_rows: 1,
					reason: 'already_claimed',
				});
				value = { jail_minutes: 1, record_id: str(rec, 'id') };
			} else if (rewardId === 'fuel_topup') {
				value = { fuel_litres: reward.litres || 0 };
			} else {
				return fail('reward_unknown');
			}
			actions.push({
				sql: `INSERT INTO ad_claims (user_id, character_id, reward_id, ad_unit, impression_id, day, value, applied, created_ms)
					VALUES ($1->>'user_id', $1->>'character_id', $1->>'reward_id', $1->>'ad_unit', $1->>'impression', $1->>'day', $1->'value', ($1->>'applied')::boolean, ($1->>'now')::bigint)`,
				args: { user_id: call.userId, character_id: c.id, reward_id: rewardId, ad_unit: adUnit, impression, day, value, applied, now: call.now },
				conflict: 'ad_impression_used',
			});
			return { reason: `ad:${rewardId}`, ref: { character_id: c.id, impression }, entries, actions, result: { reward: { id: rewardId, ...value }, remaining_today: C.store.rewarded_ads.daily_max - today - 1 } };
		},
		(r) => ({ reward: r.result['reward'], remaining_today: r.result['remaining_today'], wallet: walletAfter(call, c, r) }),
	);
}

/** Non-cash ad rewards (fuel, jail minute) are applied by the dedicated server, which collects them here. */
function adRewardsPending(call: Call, req: Payload): { [k: string]: unknown } {
	const characterId = reqId(req, 'character_id');
	const rows = call.db.query(
		"UPDATE ad_claims SET applied = true WHERE character_id = $1 AND NOT applied RETURNING reward_id, value::text AS value, created_ms",
		[characterId],
	);
	return { rewards: rows.map((r) => ({ reward_id: str(r, 'reward_id'), value: json(r, 'value', {}), created_ms: num(r, 'created_ms') })) };
}

function passXp(call: Call, req: Payload): { [k: string]: unknown } {
	const userId = reqUuid(req, 'user_id');
	const xp = reqInt(req, 'xp', 1, 10000);
	const source = reqId(req, 'source');
	const s = currentSeason(call.env, call.now);
	runIdempotent(call.db, call.now, scopedKey('srv', 'srv_pass_xp', req['idempotency_key'] === undefined ? call.nk.uuidv4() : reqIdempotencyKey(req)), () => ({ reason: 'pass_xp', ref: { user_id: userId, xp, source }, actions: [passXpAction(userId, s.season, xp)] }), () => ({}));
	const r = one(call.db, 'SELECT xp FROM season_pass WHERE user_id = $1 AND season = $2', [userId, s.season]);
	call.log.info('pass_xp', { target: userId, xp, source });
	return { season: s.season, xp: num(r, 'xp'), tier: tierForXp(num(r, 'xp')) };
}

/** Google Play notifications (including Nakama's periodic refund check) revoke refunded purchases. */
export function purchaseNotificationGoogle(
	ctx: nkruntime.Context,
	logger: nkruntime.Logger,
	nk: nkruntime.Nakama,
	purchase: nkruntime.ValidatedPurchase,
	providerPayload: string,
): void {
	const log = makeLog(logger, { hook: 'purchase_notification_google' });
	if (!purchase || !purchase.refundTime || purchase.refundTime <= 0 || !purchase.transactionId) return;
	try {
		const r = revokePurchase(nkDb(nk), purchase.transactionId, nowMs());
		log.info('purchase_refund', { revoked: r.revoked, purchase: r.purchase_id || null, payload_len: providerPayload ? providerPayload.length : 0 });
	} catch (err) {
		log.error('purchase_refund_failed', { detail: err instanceof Error ? err.message : String(err) });
	}
}

export function rpcStoreCatalog(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('store_catalog', ctx, logger, nk, payload, catalog);
}
export function rpcStoreBuyCosmetic(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('store_buy_cosmetic', ctx, logger, nk, payload, buyCosmetic);
}
export function rpcIapValidate(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('iap_validate', ctx, logger, nk, payload, iapValidate);
}
export function rpcPassStatus(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('pass_status', ctx, logger, nk, payload, passStatus);
}
export function rpcPassClaim(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('pass_claim', ctx, logger, nk, payload, passClaim);
}
export function rpcVipClaimDaily(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('vip_claim_daily', ctx, logger, nk, payload, vipDaily);
}
export function rpcAdsClaimReward(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('ads_claim_reward', ctx, logger, nk, payload, adsClaim);
}
export function rpcSrvAdRewardsPending(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_ad_rewards_pending', ctx, logger, nk, payload, adRewardsPending);
}
export function rpcSrvIapRefund(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_iap_refund', ctx, logger, nk, payload, iapRefund);
}
export function rpcSrvPassXp(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_pass_xp', ctx, logger, nk, payload, passXp);
}
