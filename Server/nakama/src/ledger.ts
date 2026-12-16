// TypeScript side of the ledger (CONTRACTS section 5). All value moves go through `post`, which
// calls the ledger_post_group SQL function once, so a move is atomic, balanced and idempotent.
import { Db, Row, json, num, one, str } from './db';
import { Reason } from './errors';

export type Currency = 'cash' | 'bank' | 'gold';
export type OwnerKind = 'character' | 'account' | 'faction' | 'system';

export interface Entry {
	owner_kind: OwnerKind;
	owner_id: string;
	currency: Currency;
	delta: number;
}

export interface ItemEntry {
	character_id: string;
	item_id: string;
	delta: number;
}

/**
 * A row change that must commit with the money. `sql` is our own constant SQL that reads its values
 * from the single jsonb parameter `$1`; `min_rows` turns a guarded UPDATE into a precondition.
 */
export interface Action {
	sql: string;
	args?: { [key: string]: unknown };
	min_rows?: number;
	reason?: Reason;
	conflict?: Reason;
}

export interface Balance {
	owner_kind: OwnerKind;
	owner_id: string;
	currency: Currency;
	balance: number;
}

export interface PostResult {
	group: string;
	duplicate: boolean;
	result: { [key: string]: unknown };
	response: { [key: string]: unknown } | null;
	balances: Balance[];
}

export interface Plan {
	reason: string;
	ref?: { [key: string]: unknown };
	entries?: Entry[];
	items?: ItemEntry[];
	actions?: Action[];
	result?: { [key: string]: unknown };
}

/** System owners. The mint issues Cash/Gold that play creates; the sink absorbs what sinks remove. */
export const SYS = {
	MINT: 'mint',
	SINK: 'sink',
	GOLD_MINT: 'gold_mint',
	GOLD_SINK: 'gold_sink',
} as const;

export function scopedKey(scope: string, rpc: string, key: string): string {
	return `${scope}:${rpc}:${key}`;
}

function parsePost(row: Row | null): PostResult {
	const r = json<PostResult | null>(row, 'r', null);
	if (!r) throw new Error('ledger_post_group returned nothing');
	r.balances = (r.balances || []).map((b) => ({ ...b, balance: Number(b.balance) }));
	return r;
}

export function post(db: Db, now: number, key: string, plan: Plan): PostResult {
	const row = one(
		db,
		'SELECT ledger_post_group($1, $2, $3::jsonb, $4::jsonb, $5::jsonb, $6::jsonb, $7::jsonb, $8)::text AS r',
		[
			key,
			plan.reason,
			JSON.stringify(plan.ref || {}),
			JSON.stringify(plan.entries || []),
			JSON.stringify(plan.items || []),
			JSON.stringify(plan.actions || []),
			JSON.stringify(plan.result || {}),
			now,
		],
	);
	return parsePost(row);
}

export function findGroup(db: Db, key: string): PostResult | null {
	const row = one(
		db,
		`SELECT jsonb_build_object('group', entry_group::text, 'duplicate', true, 'result', result, 'response', response,
			'balances', ledger_group_balances(entry_group))::text AS r
		 FROM ledger_groups WHERE idempotency_key = $1`,
		[key],
	);
	return row ? parsePost(row) : null;
}

export function storeResponse(db: Db, group: string, response: { [key: string]: unknown }): void {
	db.exec('UPDATE ledger_groups SET response = $2::jsonb WHERE entry_group = $1::uuid AND response IS NULL', [
		group,
		JSON.stringify(response),
	]);
}

/**
 * The idempotent money-RPC pattern: a repeat of a finished key returns the stored first response
 * before any validation runs (the world may have changed since); otherwise `plan` validates and
 * prices, the group is posted, and `respond` builds the response, which is stored with the group.
 */
export function runIdempotent(
	db: Db,
	now: number,
	key: string,
	plan: () => Plan,
	respond: (r: PostResult) => { [key: string]: unknown },
): { [key: string]: unknown } {
	const prior = findGroup(db, key);
	if (prior) return prior.response || respond(prior);
	const posted = post(db, now, key, plan());
	if (posted.duplicate && posted.response) return posted.response;
	const response = respond(posted);
	storeResponse(db, posted.group, response);
	return response;
}

export function balanceOf(db: Db, kind: OwnerKind, id: string, currency: Currency): number {
	const row = one(db, 'SELECT balance FROM wallet_balances WHERE owner_kind = $1 AND owner_id = $2 AND currency = $3', [kind, id, currency]);
	return num(row, 'balance');
}

export interface Wallet {
	cash: number;
	bank: number;
	gold: number;
}

export function walletFor(db: Db, characterId: string, userId: string): Wallet {
	const rows = db.query(
		`SELECT owner_kind, currency, balance FROM wallet_balances
		 WHERE (owner_kind = 'character' AND owner_id = $1) OR (owner_kind = 'account' AND owner_id = $2 AND currency = 'gold')`,
		[characterId, userId],
	);
	const w: Wallet = { cash: 0, bank: 0, gold: 0 };
	for (const r of rows) {
		const c = str(r, 'currency');
		if (c === 'cash' || c === 'bank' || c === 'gold') w[c] = num(r, 'balance');
	}
	return w;
}

export function charEntry(characterId: string, currency: 'cash' | 'bank', delta: number): Entry {
	return { owner_kind: 'character', owner_id: characterId, currency, delta };
}

export function sysEntry(id: string, currency: Currency, delta: number): Entry {
	return { owner_kind: 'system', owner_id: id, currency, delta };
}

export function goldEntry(userId: string, delta: number): Entry {
	return { owner_kind: 'account', owner_id: userId, currency: 'gold', delta };
}

/** Cash created by play (job pay, robbery loot, ad rewards) comes from the mint. */
export function mintCash(characterId: string, amount: number, currency: 'cash' | 'bank' = 'cash'): Entry[] {
	if (amount <= 0) return [];
	return [sysEntry(SYS.MINT, currency, -amount), charEntry(characterId, currency, amount)];
}

/** Cash spent on a sink (shops, fines, rent, fees) leaves the economy. */
export function sinkCash(characterId: string, amount: number, currency: 'cash' | 'bank'): Entry[] {
	if (amount <= 0) return [];
	return [charEntry(characterId, currency, -amount), sysEntry(SYS.SINK, currency, amount)];
}
