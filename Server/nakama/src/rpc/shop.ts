// Shops and inventory. Nakama prices every purchase from the generated tables, checks stock lists,
// gates (weapon licence at level 5 after a police check, unpaid challans block renewal) and the
// balance, then writes the money, the items and any document or vehicle in one ledger group.
import { Call, clientRpc, serverRpc } from '../handler';
import { num, numOrNull, one, str } from '../db';
import { fail } from '../errors';
import { Payload, optId, reqEnum, reqId, reqIdempotencyKey, reqInt } from '../validate';
import { Action, ItemEntry, runIdempotent, scopedKey, sinkCash } from '../ledger';
import { Character, documentValid, licenceState, requireLevel, requireCharacter, requireOwnCharacter, wardrobeOf } from '../repo';
import { C, firearm, price, shop, vehicle } from '../domain/content';
import { Quote, quoteAtShop } from '../domain/money';
import { gameDaysToMs } from '../domain/time';
import { random } from '../clock';
import { walletAfter } from './wallet';

/** Categories sold over the counter; fuel, services, hospital bills, rent and bail go through the server. */
const COUNTER_CATEGORIES = ['drink', 'food', 'document', 'medical', 'gear', 'ammo', 'clothing', 'vendor_stock', 'vehicle', 'firearm'];
/** Fee receipts that a later server step (test pass, licence grant) consumes. */
const RECEIPT_DOCS = ['doc_learner_licence', 'doc_driving_test', 'doc_licence_issue'];
const WEAPON_LICENCE = 'weapon_licence';
const VENDOR_PERMIT_DOC = 'doc_vendor_permit';

export function hasUnpaidChallans(call: Call, characterId: string): boolean {
	return one(call.db, 'SELECT 1 AS u FROM challans WHERE character_id = $1 AND paid_ms IS NULL LIMIT 1', [characterId]) !== null;
}

/**
 * The police check for a weapon licence: no open case, and no arrest at FIR level 3 or above in the
 * last game week.
 */
export function passesPoliceCheck(call: Call, characterId: string): boolean {
	const open = one(call.db, "SELECT 1 AS o FROM criminal_records WHERE character_id = $1 AND status = 'open' LIMIT 1", [characterId]);
	if (open) return false;
	const since = call.now - gameDaysToMs(C.economy.time.game_week_days);
	const serious = one(call.db, 'SELECT 1 AS s FROM criminal_records WHERE character_id = $1 AND fir_level >= 3 AND created_ms >= $2 LIMIT 1', [characterId, since]);
	return serious === null;
}

function makePlate(): string {
	const L = 'ABCDEFGHJKLMNPRSTUVWXYZ';
	const pick = (): string => L[Math.floor(random() * L.length)];
	const n = 1000 + Math.floor(random() * 9000);
	const district = 1 + Math.floor(random() * 9);
	// "CT" is the fictional city's registration code; no real state code is used.
	return `CT 0${district} ${pick()}${pick()} ${n}`;
}

interface Grant {
	items: ItemEntry[];
	actions: Action[];
	result: { [k: string]: unknown };
}

function documentGrant(call: Call, c: Character, q: Quote, req: Payload): Grant {
	const p = q.item!;
	const items: ItemEntry[] = [];
	const actions: Action[] = [];
	const result: { [k: string]: unknown } = {};
	if (RECEIPT_DOCS.indexOf(p.id) >= 0) {
		items.push({ character_id: c.id, item_id: p.id, delta: q.quantity });
		result['receipt'] = p.id;
		return { items, actions, result };
	}
	if (p.id === 'doc_weapon_licence') {
		requireLevel(c, C.economy.gates.weapon_licence_level);
		if (documentValid(call.db, c.id, WEAPON_LICENCE, call.now)) fail('already_owned');
		if (!passesPoliceCheck(call, c.id)) fail('police_check_failed');
		actions.push({
			sql: `INSERT INTO character_documents (character_id, doc, issued_ms, expires_ms) VALUES ($1->>'character_id', $1->>'doc', ($1->>'now')::bigint, NULL)
				ON CONFLICT (character_id, doc) DO UPDATE SET issued_ms = EXCLUDED.issued_ms, expires_ms = NULL`,
			args: { character_id: c.id, doc: WEAPON_LICENCE, now: call.now },
		});
		result['document'] = { doc: WEAPON_LICENCE, expires_ms: null };
		return { items, actions, result };
	}
	if (p.id === 'doc_licence_renewal') {
		const st = licenceState(call.db, c.id, call.now);
		if (st.status === 'suspended') fail('licence_suspended');
		if (st.status !== 'renewal_required') fail('renewal_not_needed');
		// Unpaid challans block licence renewal (docs/01).
		if (hasUnpaidChallans(call, c.id)) fail('unpaid_challans');
		actions.push({
			sql: `UPDATE licence_status SET renewal_required = false, serious_count = 0, updated_ms = ($1->>'now')::bigint
				WHERE character_id = $1->>'character_id' AND renewal_required AND suspended_until_ms <= ($1->>'now')::bigint`,
			args: { character_id: c.id, now: call.now },
			min_rows: 1,
			reason: 'renewal_not_needed',
		});
		result['licence'] = 'renewed';
		return { items, actions, result };
	}
	if (p.id === VENDOR_PERMIT_DOC) {
		const add = gameDaysToMs(p.valid_game_days || 0);
		actions.push({
			sql: `INSERT INTO character_documents (character_id, doc, issued_ms, expires_ms)
				VALUES ($1->>'character_id', $1->>'doc', ($1->>'now')::bigint, ($1->>'now')::bigint + ($1->>'add')::bigint)
				ON CONFLICT (character_id, doc) DO UPDATE SET issued_ms = EXCLUDED.issued_ms,
					expires_ms = greatest(coalesce(character_documents.expires_ms, 0), ($1->>'now')::bigint) + ($1->>'add')::bigint`,
			args: { character_id: c.id, doc: p.id, now: call.now, add },
		});
		result['document'] = { doc: p.id, valid_game_days: p.valid_game_days };
		return { items, actions, result };
	}
	// Vehicle documents: insurance and pollution certificates extend from today or from their expiry.
	const vehicleId = optId(req, 'vehicle_id');
	if (!vehicleId) return fail('vehicle_required');
	const v = one(call.db, 'SELECT id, vehicle_row FROM owned_vehicles WHERE id = $1 AND character_id = $2', [vehicleId, c.id]);
	if (!v) return fail('vehicle_not_found');
	const row = vehicle(str(v, 'vehicle_row'));
	const column = row && row.insurance_item === p.id ? 'insurance_until_ms' : row && row.puc_item === p.id ? 'puc_until_ms' : null;
	if (!column) return fail('wrong_document_for_vehicle');
	const add = gameDaysToMs(p.valid_game_days || 0);
	actions.push({
		sql: `UPDATE owned_vehicles SET ${column} = greatest(${column}, ($1->>'now')::bigint) + ($1->>'add')::bigint WHERE id = $1->>'vehicle_id'`,
		args: { vehicle_id: vehicleId, now: call.now, add },
		min_rows: 1,
		reason: 'vehicle_not_found',
	});
	result['document'] = { doc: p.id, vehicle_id: vehicleId, valid_game_days: p.valid_game_days };
	return { items, actions, result };
}

/** How many vehicles a character may own: the basic slots, the flat's, and VIP's extra ones. A lapsed VIP keeps the vehicles. */
export function garageSlots(call: Call, c: Character): number {
	const home = one(call.db, 'SELECT flat_id FROM property_ownership WHERE character_id = $1', [c.id]);
	const flat = home ? C.properties.flats.find((f) => f.id === str(home, 'flat_id')) : undefined;
	const vip = one(call.db, 'SELECT sku FROM vip_status WHERE user_id = $1 AND active_until_ms > $2', [c.user_id, call.now]);
	const tier = vip ? C.store.vip.find((v) => v.sku === str(vip, 'sku')) : undefined;
	return C.economy.property.base_garage_slots + (flat ? flat.garage_slots : 0) + (tier ? tier.extra_garage_slots : 0);
}

function grantFor(call: Call, c: Character, q: Quote, req: Payload): Grant {
	if (q.kind === 'vehicle') {
		const v = vehicle(q.itemId)!;
		if (!v.player_drivable || v.faction_only) fail('not_sold_here');
		const owned = num(one(call.db, 'SELECT count(*)::int AS n FROM owned_vehicles WHERE character_id = $1', [c.id]), 'n');
		if (owned >= garageSlots(call, c)) fail('garage_full');
		const id = call.nk.uuidv4();
		const plate = makePlate();
		return {
			items: [],
			actions: [
				{
					sql: `INSERT INTO owned_vehicles (id, character_id, vehicle_row, plate, registered_ms, created_ms)
						VALUES ($1->>'id', $1->>'character_id', $1->>'row', $1->>'plate', ($1->>'now')::bigint, ($1->>'now')::bigint)`,
					args: { id, character_id: c.id, row: v.id, plate, now: call.now },
					conflict: 'conflict',
				},
			],
			result: { vehicle: { id, vehicle_row: v.id, plate } },
		};
	}
	if (q.kind === 'firearm') {
		const f = firearm(q.itemId)!;
		if (!f.civilian_licensable) fail('not_licensable');
		if (!documentValid(call.db, c.id, WEAPON_LICENCE, call.now)) fail('weapon_licence_required');
		return { items: [{ character_id: c.id, item_id: f.id, delta: q.quantity }], actions: [], result: {} };
	}
	const p = q.item!;
	if (p.requires === WEAPON_LICENCE && !documentValid(call.db, c.id, WEAPON_LICENCE, call.now)) fail('weapon_licence_required');
	if (p.category === 'document') return documentGrant(call, c, q, req);
	if (p.category === 'vendor_stock' && p.yields) {
		return { items: [{ character_id: c.id, item_id: p.yields.item, delta: p.yields.units * q.quantity }], actions: [], result: {} };
	}
	if (p.category === 'ammo') {
		return { items: [{ character_id: c.id, item_id: p.id, delta: (p.units || 1) * q.quantity }], actions: [], result: { rounds: (p.units || 1) * q.quantity } };
	}
	return { items: [{ character_id: c.id, item_id: p.id, delta: q.quantity }], actions: [], result: {} };
}

function buy(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const shopId = reqId(req, 'shop_id');
	const itemId = reqId(req, 'item_id');
	const quantity = reqInt(req, 'quantity', 1, 50);
	const payFrom = reqEnum(req, 'pay_from', ['cash', 'bank'] as const);
	const expected = reqInt(req, 'expected_total', 0, 1000000000);
	const key = scopedKey(call.userId, 'shop_buy', reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const s = shop(shopId);
			if (!s) return fail('shop_not_found');
			if (s.requires === WEAPON_LICENCE && !documentValid(call.db, c.id, WEAPON_LICENCE, call.now)) fail('weapon_licence_required');
			const q = quoteAtShop(s, itemId, quantity);
			if (COUNTER_CATEGORIES.indexOf(q.category) < 0) fail('not_sold_here', `${q.category} is charged by the game server`);
			if ((q.kind !== 'item' || q.category === 'document') && quantity !== 1) fail('bad_payload', 'quantity must be 1');
			// The client sends what it showed the player; a mismatch means the table changed under them.
			if (q.total !== expected) fail('price_changed', `total is ${q.total}`);
			const g = grantFor(call, c, q, req);
			return {
				reason: `shop:${s.id}`,
				ref: { character_id: c.id, shop_id: s.id, item_id: itemId, quantity, total: q.total },
				actions: g.actions,
				entries: sinkCash(c.id, q.total, payFrom),
				items: g.items,
				result: { total: q.total, granted: g.result, items: g.items.map((i) => ({ item_id: i.item_id, quantity: i.delta })) },
			};
		},
		(r) => ({ wallet: walletAfter(call, c, r), items: r.result['items'], total: r.result['total'], granted: r.result['granted'] }),
	);
}

export function vehicleDocs(call: Call, characterId: string): { [k: string]: unknown }[] {
	return call.db
		.query('SELECT id, vehicle_row, plate, registered_ms, insurance_until_ms, puc_until_ms FROM owned_vehicles WHERE character_id = $1 ORDER BY created_ms', [characterId])
		.map((v) => {
			const row = vehicle(str(v, 'vehicle_row'));
			const ins = num(v, 'insurance_until_ms');
			const puc = num(v, 'puc_until_ms');
			return {
				id: str(v, 'id'),
				vehicle_row: str(v, 'vehicle_row'),
				plate: str(v, 'plate'),
				class: row ? row.class : null,
				licence_class: row ? row.licence : null,
				registration: { valid: true, registered_ms: num(v, 'registered_ms') },
				insurance: { required: !!(row && row.insurance_item), valid: ins > call.now, expires_ms: ins || null, item: row ? row.insurance_item : null },
				puc: { required: !!(row && row.puc_item), valid: puc > call.now, expires_ms: puc || null, item: row ? row.puc_item : null },
			};
		});
}

export function characterDocs(call: Call, characterId: string): { [k: string]: unknown } {
	const docs = call.db.query('SELECT doc, issued_ms, expires_ms FROM character_documents WHERE character_id = $1', [characterId]).map((d) => {
		const exp = numOrNull(d, 'expires_ms');
		return { doc: str(d, 'doc'), issued_ms: num(d, 'issued_ms'), expires_ms: exp, valid: exp === null || exp > call.now };
	});
	return { documents: docs, licence: licenceState(call.db, characterId, call.now) };
}

function inventoryList(call: Call, req: Payload): { [k: string]: unknown } {
	return inventoryOf(call, requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id')));
}

/** The game server reads what a character owns, for example which weapons it may draw. */
function srvInventoryList(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	return { ...inventoryOf(call, c), wardrobe: wardrobeOf(call.db, c) };
}

function inventoryOf(call: Call, c: Character): { [k: string]: unknown } {
	const items = call.db
		.query('SELECT item_id, quantity FROM inventory WHERE character_id = $1 AND quantity > 0 ORDER BY item_id', [c.id])
		.map((r) => {
			const id = str(r, 'item_id');
			const p = price(id);
			const f = firearm(id);
			return { item_id: id, quantity: num(r, 'quantity'), name: p ? p.name : f ? f.name : id, category: p ? p.category : f ? 'firearm' : 'other' };
		});
	const docs = characterDocs(call, c.id);
	return { items, vehicles: vehicleDocs(call, c.id), garage_slots: garageSlots(call, c), documents: docs['documents'], licence: docs['licence'] };
}

export function rpcShopBuy(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('shop_buy', ctx, logger, nk, payload, buy);
}
export function rpcInventoryList(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('inventory_list', ctx, logger, nk, payload, inventoryList);
}



export function rpcSrvInventoryList(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_inventory_list', ctx, logger, nk, payload, srvInventoryList);
}
