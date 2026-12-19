// Property: 12 flats that exist once per city server (one flat per character), chawl rooms rented
// per game week, and property tax per game week (properties.json, economy.json). Uniqueness is held
// by the database (primary keys), so two buyers racing for one flat cannot both pay.
import { Call, clientRpc } from '../handler';
import { num, one, str } from '../db';
import { fail } from '../errors';
import { Payload, optId, reqEnum, reqId, reqIdempotencyKey } from '../validate';
import { runIdempotent, scopedKey, sinkCash } from '../ledger';
import { requireLevel, requireOwnCharacter } from '../repo';
import { C, Room, flat, isStoryRoom, price, room } from '../domain/content';
import { roundHalfUp } from '../domain/money';
import { gameDaysToMs } from '../domain/time';
import { isOnlineOpen } from './campaign';
import { walletAfter } from './wallet';

function rentPeriodMs(): number {
	return gameDaysToMs(C.economy.property.room_rent_period_game_days);
}

function weekMs(): number {
	return gameDaysToMs(C.economy.time.game_week_days);
}

/** Rent may be paid at most this many periods ahead. */
const MAX_RENT_PERIODS_AHEAD = 2;

export function taxDue(flatPrice: number, paidUntilMs: number, now: number): { weeks: number; amount: number } {
	if (now <= paidUntilMs) return { weeks: 0, amount: 0 };
	const weeks = Math.ceil((now - paidUntilMs) / weekMs());
	const amount = roundHalfUp((flatPrice * C.economy.property.property_tax_percent_per_game_week * weeks) / 100);
	return { weeks, amount };
}

function list(call: Call, req: Payload): { [k: string]: unknown } {
	const serverId = reqId(req, 'server_id');
	const owners: { [flat: string]: { character_id: string; name: string; tax_paid_until_ms: number; price: number } } = {};
	for (const r of call.db.query(
		`SELECT p.flat_id, p.character_id, p.tax_paid_until_ms, p.price, c.name FROM property_ownership p
		 JOIN characters c ON c.id = p.character_id WHERE p.server_id = $1`,
		[serverId],
	)) {
		owners[str(r, 'flat_id')] = { character_id: str(r, 'character_id'), name: str(r, 'name'), tax_paid_until_ms: num(r, 'tax_paid_until_ms'), price: num(r, 'price') };
	}
	const tenants: { [room: string]: { character_id: string; paid_until_ms: number } } = {};
	for (const r of call.db.query('SELECT room_id, character_id, paid_until_ms FROM tenancies WHERE server_id = $1 AND paid_until_ms > $2', [serverId, call.now])) {
		tenants[str(r, 'room_id')] = { character_id: str(r, 'character_id'), paid_until_ms: num(r, 'paid_until_ms') };
	}
	const mine = optId(req, 'character_id');
	const prologue = !isOnlineOpen(call.db, call.userId);
	const flats = C.properties.flats.map((f) => {
		const o = owners[f.id];
		const own = !!(o && mine && o.character_id === mine);
		return {
			id: f.id,
			name: f.name,
			zone: f.zone,
			bhk: (f as unknown as { bhk?: number }).bhk,
			price: f.price,
			min_level: Math.max(f.min_level, C.economy.gates.buy_property_level),
			owner: o ? { character_id: o.character_id, name: o.name } : null,
			tax_due: own ? taxDue(o.price, o.tax_paid_until_ms, call.now) : undefined,
		};
	});
	const storyRoom = C.properties.story_room;
	const storyTenant = mine ? tenants[`${storyRoom.id}:${mine}`] : undefined;
	const listed: Room[] = prologue ? [storyRoom] : C.properties.rooms.concat(storyTenant ? [storyRoom] : []);
	const rooms = listed.map((r) => {
		const t = r === storyRoom ? storyTenant : tenants[r.id];
		const rent = price(r === storyRoom && !t ? storyRoom.first_rent_item : r.rent_item);
		return {
			id: r.id,
			name: r.name,
			zone: r.zone,
			rent: rent ? rent.price : null,
			period_game_days: C.economy.property.room_rent_period_game_days,
			min_level: prologue ? 1 : Math.max(r.min_level, C.economy.gates.rent_room_level),
			taken: !!t,
			mine: !!(t && mine && t.character_id === mine),
			paid_until_ms: t && mine && t.character_id === mine ? t.paid_until_ms : undefined,
		};
	});
	return { flats, rooms };
}

function buyFlat(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const flatId = reqId(req, 'flat_id');
	const payFrom = req['pay_from'] === undefined ? 'bank' : reqEnum(req, 'pay_from', ['cash', 'bank'] as const);
	const key = scopedKey(call.userId, 'property_buy_flat', reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const f = flat(flatId);
			if (!f) return fail('flat_not_found');
			requireLevel(c, Math.max(f.min_level, C.economy.gates.buy_property_level));
			if (one(call.db, 'SELECT 1 AS t FROM property_ownership WHERE server_id = $1 AND flat_id = $2', [c.server_id, f.id])) fail('flat_owned');
			if (one(call.db, 'SELECT 1 AS t FROM property_ownership WHERE character_id = $1', [c.id])) fail('already_own_flat');
			return {
				reason: 'property_buy_flat',
				ref: { character_id: c.id, server_id: c.server_id, flat_id: f.id, price: f.price },
				actions: [
					{
						sql: `INSERT INTO property_ownership (server_id, flat_id, character_id, price, bought_ms, tax_paid_until_ms)
							VALUES ($1->>'server_id', $1->>'flat_id', $1->>'character_id', ($1->>'price')::bigint, ($1->>'now')::bigint, ($1->>'now')::bigint)`,
						args: { server_id: c.server_id, flat_id: f.id, character_id: c.id, price: f.price, now: call.now },
					},
				],
				entries: sinkCash(c.id, f.price, payFrom),
				result: { property: { server_id: c.server_id, flat_id: f.id, price: f.price, bought_ms: call.now } },
			};
		},
		(r) => ({ wallet: walletAfter(call, c, r), property: r.result['property'] }),
	);
}

function rentRoom(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const roomId = reqId(req, 'room_id');
	// A newcomer has only cash: nothing has reached the bank yet.
	const payFrom = req['pay_from'] === undefined ? (isStoryRoom(roomId) ? 'cash' : 'bank') : reqEnum(req, 'pay_from', ['cash', 'bank'] as const);
	const key = scopedKey(call.userId, 'property_rent_room', reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const r = room(roomId);
			if (!r) return fail('room_not_found');
			// The hero of the prologue rents Shanta Tai's room, at any level; everyone else rents the city's eight.
			const story = isStoryRoom(roomId);
			if (story === isOnlineOpen(call.db, c.user_id)) fail('room_not_found');
			if (!story) requireLevel(c, Math.max(r.min_level, C.economy.gates.rent_room_level));
			const saved = story ? `${r.id}:${c.id}` : r.id;
			const rent = price(story ? C.properties.story_room.first_rent_item : r.rent_item)!.price || 0;
			const until = call.now + rentPeriodMs();
			const existing = one(call.db, 'SELECT room_id, paid_until_ms FROM tenancies WHERE character_id = $1', [c.id]);
			if (existing && num(existing, 'paid_until_ms') > call.now) fail('already_renting');
			const holder = one(call.db, 'SELECT character_id FROM tenancies WHERE server_id = $1 AND room_id = $2 AND paid_until_ms > $3', [c.server_id, saved, call.now]);
			if (holder) fail('room_taken');
			return {
				reason: 'property_rent_room',
				ref: { character_id: c.id, server_id: c.server_id, room_id: r.id, rent },
				actions: [
					// A lapsed tenancy (of this room, or this character's old room) makes way for the new one.
					{
						sql: `DELETE FROM tenancies WHERE paid_until_ms <= ($1->>'now')::bigint
							AND ((server_id = $1->>'server_id' AND room_id = $1->>'room_id') OR character_id = $1->>'character_id')`,
						args: { server_id: c.server_id, room_id: saved, character_id: c.id, now: call.now },
					},
					{
						sql: `INSERT INTO tenancies (server_id, room_id, character_id, started_ms, paid_until_ms)
							VALUES ($1->>'server_id', $1->>'room_id', $1->>'character_id', ($1->>'now')::bigint, ($1->>'until')::bigint)`,
						args: { server_id: c.server_id, room_id: saved, character_id: c.id, now: call.now, until },
					},
				],
				entries: sinkCash(c.id, rent, payFrom),
				result: { tenancy: { server_id: c.server_id, room_id: r.id, paid_until_ms: until, rent } },
			};
		},
		(res) => ({ wallet: walletAfter(call, c, res), tenancy: res.result['tenancy'] }),
	);
}

function payRent(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const payFrom = req['pay_from'] === undefined ? 'bank' : reqEnum(req, 'pay_from', ['cash', 'bank'] as const);
	const key = scopedKey(call.userId, 'property_pay_rent', reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const t = one(call.db, 'SELECT server_id, room_id, paid_until_ms FROM tenancies WHERE character_id = $1', [c.id]);
			if (!t) return fail('not_tenant');
			const r = room(str(t, 'room_id'));
			if (!r) return fail('room_not_found');
			const paidUntil = num(t, 'paid_until_ms');
			if (paidUntil > call.now + rentPeriodMs() * (MAX_RENT_PERIODS_AHEAD - 1)) fail('nothing_due', 'rent is paid ahead');
			const rent = price(r.rent_item)!.price || 0;
			const until = Math.max(paidUntil, call.now) + rentPeriodMs();
			return {
				reason: 'property_pay_rent',
				ref: { character_id: c.id, room_id: r.id, rent },
				actions: [
					{
						// Guarded on the old paid_until so a lapsed room someone else took cannot be paid for.
						sql: `UPDATE tenancies SET paid_until_ms = ($1->>'until')::bigint
							WHERE character_id = $1->>'character_id' AND paid_until_ms = ($1->>'old')::bigint`,
						args: { character_id: c.id, until, old: paidUntil },
						min_rows: 1,
						reason: 'not_tenant',
					},
				],
				entries: sinkCash(c.id, rent, payFrom),
				result: { tenancy: { server_id: str(t, 'server_id'), room_id: r.id, paid_until_ms: until, rent } },
			};
		},
		(res) => ({ wallet: walletAfter(call, c, res), tenancy: res.result['tenancy'] }),
	);
}

function payTax(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const payFrom = req['pay_from'] === undefined ? 'bank' : reqEnum(req, 'pay_from', ['cash', 'bank'] as const);
	const key = scopedKey(call.userId, 'property_pay_tax', reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const o = one(call.db, 'SELECT flat_id, price, tax_paid_until_ms FROM property_ownership WHERE character_id = $1', [c.id]);
			if (!o) return fail('not_owner');
			const paidUntil = num(o, 'tax_paid_until_ms');
			const due = taxDue(num(o, 'price'), paidUntil, call.now);
			if (due.amount <= 0) fail('nothing_due');
			const until = paidUntil + due.weeks * weekMs();
			return {
				reason: 'property_tax',
				ref: { character_id: c.id, flat_id: str(o, 'flat_id'), weeks: due.weeks, amount: due.amount },
				actions: [
					{
						sql: `UPDATE property_ownership SET tax_paid_until_ms = ($1->>'until')::bigint
							WHERE character_id = $1->>'character_id' AND tax_paid_until_ms = ($1->>'old')::bigint`,
						args: { character_id: c.id, until, old: paidUntil },
						min_rows: 1,
						reason: 'conflict',
					},
				],
				entries: sinkCash(c.id, due.amount, payFrom),
				result: { tax: { weeks: due.weeks, amount: due.amount, paid_until_ms: until } },
			};
		},
		(res) => ({ wallet: walletAfter(call, c, res), tax: res.result['tax'] }),
	);
}

export function rpcPropertyList(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('property_list', ctx, logger, nk, payload, list);
}
export function rpcPropertyBuyFlat(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('property_buy_flat', ctx, logger, nk, payload, buyFlat);
}
export function rpcPropertyRentRoom(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('property_rent_room', ctx, logger, nk, payload, rentRoom);
}
export function rpcPropertyPayRent(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('property_pay_rent', ctx, logger, nk, payload, payRent);
}
export function rpcPropertyPayTax(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('property_pay_tax', ctx, logger, nk, payload, payTax);
}
