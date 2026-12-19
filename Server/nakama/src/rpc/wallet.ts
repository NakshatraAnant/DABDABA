// Wallet and bank: balances, deposits, withdrawals, player transfers (5% fee to the sink, both
// players level 10+, daily cap), robbery transfers (never from a protected new player), server
// charges for fuel, services and hospital bills, and item consumption.
import { Call, clientRpc, serverRpc } from '../handler';
import { fail } from '../errors';
import { Payload, reqEnum, reqId, reqIdempotencyKey, reqInt, reqNumber, optInt, optString } from '../validate';
import { num, str } from '../db';
import {
	Action,
	Entry,
	PostResult,
	SYS,
	charEntry,
	runIdempotent,
	scopedKey,
	sinkCash,
	sysEntry,
	walletFor,
	Wallet,
	balanceOf,
} from '../ledger';
import { Character, getProfile, isNewPlayer, requireCharacter, requireOwnCharacter } from '../repo';
import { C, price } from '../domain/content';
import { quoteItem, transferFee } from '../domain/money';
import { istDay } from '../domain/time';
import { requireOnlineCity } from './campaign';

const MAX_AMOUNT = 1000000000;

function walletOf(call: Call, c: Character): Wallet {
	return walletFor(call.db, c.id, c.user_id);
}

/** Wallet after a group, taking the group's own balances so a replay shows what the first call showed. */
export function walletAfter(call: Call, c: Character, r: PostResult): Wallet {
	const w = walletOf(call, c);
	for (const b of r.balances) {
		if (b.owner_kind === 'character' && b.owner_id === c.id && (b.currency === 'cash' || b.currency === 'bank')) w[b.currency] = b.balance;
		if (b.owner_kind === 'account' && b.owner_id === c.user_id && b.currency === 'gold') w.gold = b.balance;
	}
	return w;
}

function walletGet(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const w = walletOf(call, c);
	return { cash: w.cash, bank: w.bank, gold: w.gold };
}

/** Cash and bank movements of one character, newest first. Reads the ledger itself, so it always adds up. */
function statement(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const before = optInt(req, 'before_id', 1, Number.MAX_SAFE_INTEGER);
	const rows = call.db.query(
		`SELECT id, currency, delta, balance_after, reason, created_ms FROM ledger_entries
		 WHERE owner_kind = 'character' AND owner_id = $1 AND currency IN ('cash', 'bank') AND ($2::bigint IS NULL OR id < $2::bigint) ORDER BY id DESC LIMIT 50`,
		[c.id, before],
	);
	return {
		entries: rows.map((x) => ({
			id: num(x, 'id'),
			currency: str(x, 'currency'),
			delta: num(x, 'delta'),
			balance_after: num(x, 'balance_after'),
			reason: str(x, 'reason'),
			created_ms: num(x, 'created_ms'),
		})),
	};
}

function moveBetween(call: Call, req: Payload, from: 'cash' | 'bank', to: 'cash' | 'bank', rpc: string): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const amount = reqInt(req, 'amount', 1, MAX_AMOUNT);
	const key = scopedKey(call.userId, rpc, reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => ({ reason: rpc, ref: { character_id: c.id, amount }, entries: [charEntry(c.id, from, -amount), charEntry(c.id, to, amount)] }),
		(r) => ({ wallet: walletAfter(call, c, r) }),
	);
}

/** Guarded upsert that adds to today's transfer total only while it stays within the cap. */
export function dailyCapAction(characterId: string, day: string, direction: 'out' | 'in', amount: number, cap: number): Action {
	return {
		sql: `INSERT INTO transfer_daily (character_id, day, direction, total)
			SELECT $1->>'character_id', $1->>'day', $1->>'direction', ($1->>'amount')::bigint
			WHERE ($1->>'amount')::bigint <= ($1->>'cap')::bigint
			ON CONFLICT (character_id, day, direction) DO UPDATE SET total = transfer_daily.total + EXCLUDED.total
			WHERE transfer_daily.total + EXCLUDED.total <= ($1->>'cap')::bigint`,
		args: { character_id: characterId, day, direction, amount, cap },
		min_rows: 1,
		reason: 'daily_cap',
	};
}

function transfer(call: Call, req: Payload): { [k: string]: unknown } {
	const from = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	requireOnlineCity(call.db, call.userId);
	const toId = reqId(req, 'to_character_id');
	const amount = reqInt(req, 'amount', 1, MAX_AMOUNT);
	const key = scopedKey(call.userId, 'bank_transfer', reqIdempotencyKey(req));
	const t = C.economy.transfers;
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			if (toId === from.id) fail('self_transfer');
			const to = requireCharacter(call.db, toId);
			if (to.server_id !== from.server_id) fail('character_not_found', 'recipient is on another server');
			if (to.user_id === from.user_id) fail('self_transfer', 'same account');
			if (amount < t.min_amount) fail('bad_amount', `minimum ${t.min_amount}`);
			if (from.level < t.min_level_both_parties || to.level < t.min_level_both_parties) fail('level_too_low', `both players need level ${t.min_level_both_parties}`);
			const fee = transferFee(amount);
			const day = istDay(call.now);
			return {
				reason: 'bank_transfer',
				ref: { from: from.id, to: to.id, amount, fee },
				actions: [dailyCapAction(from.id, day, 'out', amount, t.daily_cap_cash), dailyCapAction(to.id, day, 'in', amount, t.daily_cap_cash)],
				entries: [
					charEntry(from.id, 'bank', -(amount + fee)),
					charEntry(to.id, 'bank', amount),
					sysEntry(SYS.SINK, 'bank', fee),
				],
				result: { fee },
			};
		},
		(r) => ({ wallet: walletAfter(call, from, r), fee: Number(r.result['fee'] || 0) }),
	);
}

function cashTransfer(call: Call, req: Payload): { [k: string]: unknown } {
	const fromId = reqId(req, 'from_character_id');
	const toId = reqId(req, 'to_character_id');
	const amount = reqInt(req, 'amount', 1, MAX_AMOUNT);
	reqEnum(req, 'reason', ['robbery'] as const);
	const key = scopedKey('srv', 'srv_cash_transfer', reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			if (fromId === toId) fail('self_transfer');
			const victim = requireCharacter(call.db, fromId);
			const robber = requireCharacter(call.db, toId);
			if (victim.server_id !== robber.server_id) fail('character_not_found', 'different servers');
			// New players cannot be robbed for their first 3 hours of play (docs/01).
			if (isNewPlayer(getProfile(call.db, victim.user_id))) fail('new_player_protected');
			return {
				reason: 'robbery',
				ref: { from: victim.id, to: robber.id, amount },
				entries: [charEntry(victim.id, 'cash', -amount), charEntry(robber.id, 'cash', amount)],
			};
		},
		(r) => {
			const victim = requireCharacter(call.db, fromId);
			const robber = requireCharacter(call.db, toId);
			return { from_wallet: walletAfter(call, victim, r), to_wallet: walletAfter(call, robber, r), amount };
		},
	);
}

/** Categories the dedicated server charges for (the world interaction is on the game server). */
const CHARGEABLE = ['fuel', 'service', 'hospital'];
/** Bills a player cannot refuse: what they cannot pay is written off rather than blocking care. */
const INVOLUNTARY = ['hospital'];
const INVOLUNTARY_ITEMS = ['svc_tow'];

function charge(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const itemId = reqId(req, 'item_id');
	const payFrom = reqEnum(req, 'pay_from', ['cash', 'bank'] as const);
	const why = optString(req, 'reason', 64) || 'charge';
	const p = price(itemId);
	if (!p) fail('item_not_found', itemId);
	if (CHARGEABLE.indexOf(p.category) < 0) fail('not_chargeable', p.category);
	const quantity = typeof p.price_per_unit === 'number' ? reqNumber(req, 'quantity', 0.001, 1000) : reqInt(req, 'quantity', 1, 100);
	const key = scopedKey('srv', 'srv_charge', reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const total = quoteItem(p, quantity).total;
			const other = payFrom === 'cash' ? 'bank' : 'cash';
			const involuntary = INVOLUNTARY.indexOf(p.category) >= 0 || INVOLUNTARY_ITEMS.indexOf(p.id) >= 0;
			let entries: Entry[];
			let waived = 0;
			if (!involuntary) {
				entries = sinkCash(c.id, total, payFrom);
			} else {
				const first = Math.min(total, balanceOf(call.db, 'character', c.id, payFrom));
				const second = Math.min(total - first, balanceOf(call.db, 'character', c.id, other));
				waived = total - first - second;
				entries = sinkCash(c.id, first, payFrom).concat(sinkCash(c.id, second, other));
			}
			return {
				reason: `charge:${p.id}`,
				ref: { character_id: c.id, item_id: p.id, quantity, total, why, waived },
				entries,
				result: { total, waived, charged: total - waived },
			};
		},
		(r) => ({ wallet: walletAfter(call, c, r), total: r.result['total'], charged: r.result['charged'], waived: r.result['waived'] }),
	);
}

function consume(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const itemId = reqId(req, 'item_id');
	const quantity = reqInt(req, 'quantity', 1, 1000);
	const given = req['idempotency_key'] === undefined ? null : reqIdempotencyKey(req);
	const key = scopedKey('srv', 'srv_item_consume', given || call.nk.uuidv4());
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => ({ reason: 'consume', ref: { character_id: c.id, item_id: itemId, quantity }, items: [{ character_id: c.id, item_id: itemId, delta: -quantity }] }),
		() => {
			const left = call.db.query('SELECT quantity FROM inventory WHERE character_id = $1 AND item_id = $2', [c.id, itemId]);
			return { item_id: itemId, quantity: left.length ? Number(left[0]['quantity']) : 0 };
		},
	);
}

export function rpcWalletGet(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('wallet_get', ctx, logger, nk, payload, walletGet);
}
export function rpcBankDeposit(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('bank_deposit', ctx, logger, nk, payload, (call, req) => moveBetween(call, req, 'cash', 'bank', 'bank_deposit'));
}
export function rpcBankWithdraw(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('bank_withdraw', ctx, logger, nk, payload, (call, req) => moveBetween(call, req, 'bank', 'cash', 'bank_withdraw'));
}
export function rpcBankTransfer(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('bank_transfer', ctx, logger, nk, payload, transfer);
}
export function rpcSrvCashTransfer(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_cash_transfer', ctx, logger, nk, payload, cashTransfer);
}
export function rpcSrvCharge(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_charge', ctx, logger, nk, payload, charge);
}
export function rpcSrvItemConsume(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_item_consume', ctx, logger, nk, payload, consume);
}
export function rpcBankStatement(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('bank_statement', ctx, logger, nk, payload, statement);
}
