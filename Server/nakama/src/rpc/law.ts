// Law: e-challans and licence status (3 serious offences suspend for 7 game days, unpaid challans
// block renewal), driving licences, criminal records, bail and jail, police stop document checks,
// robbery and heist payouts with server-wide cooldowns, and heat events.
import { Call, clientRpc, serverRpc } from '../handler';
import { bool, json, num, numOrNull, one, str } from '../db';
import { fail } from '../errors';
import {
	Payload,
	optBool,
	optId,
	optObject,
	optString,
	reqEnum,
	reqId,
	reqIdempotencyKey,
	reqInt,
	reqObject,
	reqString,
	reqStringArray,
} from '../validate';
import { Action, Entry, balanceOf, mintCash, runIdempotent, scopedKey, sinkCash } from '../ledger';
import { Character, hasLicence, licenceState, membership, requireCharacter, requireOwnCharacter } from '../repo';
import { C, crime, firLevel, heist, offence, price, shop, shopRobberyCooldownGameDays, vehicle } from '../domain/content';
import { gameDaysToMs } from '../domain/time';
import { randomInt } from '../clock';
import { writeMilestone } from './campaign';
import { walletAfter } from './wallet';

function challanView(r: { [k: string]: unknown }, now: number): { [k: string]: unknown } {
	const paid = numOrNull(r, 'paid_ms');
	return {
		id: str(r, 'id'),
		offence_id: str(r, 'offence_id'),
		vehicle_id: str(r, 'vehicle_id') || null,
		amount: num(r, 'amount'),
		serious: bool(r, 'serious'),
		repeat: bool(r, 'is_repeat'),
		court_referred: bool(r, 'court_referred'),
		issued_by: str(r, 'issued_by'),
		evidence: { kind: str(r, 'evidence_kind'), ref: str(r, 'evidence_ref') },
		issued_ms: num(r, 'issued_ms'),
		due_ms: num(r, 'due_ms'),
		overdue: paid === null && num(r, 'due_ms') < now,
		paid_ms: paid,
	};
}

const CHALLAN_COLS = 'id, offence_id, vehicle_id, amount, serious, is_repeat, court_referred, issued_by, evidence_kind, evidence_ref, issued_ms, due_ms, paid_ms';

function challanIssue(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const o = offence(reqId(req, 'offence_id'));
	if (!o) return fail('offence_not_found');
	const vehicleId = optId(req, 'vehicle_id');
	const issuedBy = reqString(req, 'issued_by', 80);
	const evidence = reqObject(req, 'evidence');
	const evKind = reqId(evidence, 'kind');
	const evRef = reqString(evidence, 'ref', 200);
	const location = optObject(req, 'location') || {};
	if (vehicleId) {
		const v = one(call.db, 'SELECT vehicle_row FROM owned_vehicles WHERE id = $1', [vehicleId]);
		const row = v ? vehicle(str(v, 'vehicle_row')) : undefined;
		if (row && o.applies_to.indexOf(row.class) < 0) fail('offence_not_applicable', `${o.id} does not apply to ${row.class}`);
	}
	const key = `challan:${c.id}:${o.id}:${evKind}:${evRef}`;
	const lic = C.economy.licence;
	const id = call.nk.uuidv4();
	runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const prior = num(one(call.db, 'SELECT count(*)::int AS n FROM challans WHERE character_id = $1 AND offence_id = $2', [c.id, o.id]), 'n');
			const repeat = prior > 0;
			const amount = repeat ? o.repeat_fine : o.fine;
			const actions: Action[] = [
				{
					sql: `INSERT INTO challans (id, character_id, offence_id, vehicle_id, amount, serious, is_repeat, court_referred, issued_by,
							evidence_kind, evidence_ref, location, issued_ms, due_ms)
						VALUES ($1->>'id', $1->>'character_id', $1->>'offence_id', nullif($1->>'vehicle_id', ''), ($1->>'amount')::bigint,
							($1->>'serious')::boolean, ($1->>'repeat')::boolean, ($1->>'court')::boolean, $1->>'issued_by',
							$1->>'ev_kind', $1->>'ev_ref', $1->'location', ($1->>'now')::bigint, ($1->>'due')::bigint)`,
					args: {
						id,
						character_id: c.id,
						offence_id: o.id,
						vehicle_id: vehicleId || '',
						amount,
						serious: o.serious,
						repeat,
						court: repeat && o.court_on_repeat,
						issued_by: issuedBy,
						ev_kind: evKind,
						ev_ref: evRef,
						location,
						now: call.now,
						due: call.now + gameDaysToMs(C.fines.due_game_days),
					},
				},
			];
			if (o.serious || o.suspends_licence) {
				actions.push(
					{
						sql: `INSERT INTO licence_status (character_id, updated_ms) VALUES ($1->>'character_id', ($1->>'now')::bigint)
							ON CONFLICT (character_id) DO NOTHING`,
						args: { character_id: c.id, now: call.now },
					},
					{
						// The count and the suspension are decided in one statement so concurrent challans count correctly.
						sql: `UPDATE licence_status SET
								suspended_until_ms = CASE WHEN ($1->>'suspends')::boolean OR serious_count + ($1->>'inc')::int >= ($1->>'threshold')::int
									THEN greatest(suspended_until_ms, ($1->>'now')::bigint) + ($1->>'length')::bigint ELSE suspended_until_ms END,
								renewal_required = renewal_required OR ($1->>'suspends')::boolean OR serious_count + ($1->>'inc')::int >= ($1->>'threshold')::int,
								suspensions = suspensions + CASE WHEN ($1->>'suspends')::boolean OR serious_count + ($1->>'inc')::int >= ($1->>'threshold')::int THEN 1 ELSE 0 END,
								serious_count = CASE WHEN ($1->>'suspends')::boolean OR serious_count + ($1->>'inc')::int >= ($1->>'threshold')::int
									THEN 0 ELSE serious_count + ($1->>'inc')::int END,
								updated_ms = ($1->>'now')::bigint
							WHERE character_id = $1->>'character_id'`,
						args: {
							character_id: c.id,
							now: call.now,
							suspends: !!o.suspends_licence,
							inc: o.serious ? 1 : 0,
							threshold: lic.serious_offences_for_suspension,
							length: gameDaysToMs(lic.suspension_game_days),
						},
					},
				);
			}
			return { reason: 'challan_issue', ref: { character_id: c.id, offence_id: o.id, amount }, actions };
		},
		() => ({}),
	);
	const row = one(call.db, `SELECT ${CHALLAN_COLS} FROM challans WHERE character_id = $1 AND offence_id = $2 AND evidence_kind = $3 AND evidence_ref = $4`, [
		c.id,
		o.id,
		evKind,
		evRef,
	]);
	return { challan: row ? challanView(row, call.now) : null, licence: licenceState(call.db, c.id, call.now) };
}

function challanList(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const rows = call.db.query(`SELECT ${CHALLAN_COLS} FROM challans WHERE character_id = $1 ORDER BY (paid_ms IS NULL) DESC, issued_ms DESC LIMIT 200`, [c.id]);
	const lic = licenceState(call.db, c.id, call.now);
	return {
		challans: rows.map((r) => challanView(r, call.now)),
		licence: { status: lic.status, serious_count: lic.serious_count, suspended_until: lic.suspended_until, classes: lic.classes },
	};
}

function challanPay(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const ids = reqStringArray(req, 'challan_ids', 1, 50, 64);
	const payFrom = req['pay_from'] === undefined ? 'bank' : reqEnum(req, 'pay_from', ['cash', 'bank'] as const);
	const key = scopedKey(call.userId, 'challan_pay', reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const unique = ids.filter((v, i) => ids.indexOf(v) === i);
			const rows = call.db.query(
				'SELECT id, amount FROM challans WHERE character_id = $1 AND paid_ms IS NULL AND id IN (SELECT jsonb_array_elements_text($2::jsonb))',
				[c.id, JSON.stringify(unique)],
			);
			if (rows.length !== unique.length) fail('challan_not_found', 'unknown, paid or not yours');
			const total = rows.reduce((s, r) => s + num(r, 'amount'), 0);
			return {
				reason: 'challan_pay',
				ref: { character_id: c.id, challan_ids: unique, total },
				actions: [
					{
						sql: `UPDATE challans SET paid_ms = ($1->>'now')::bigint WHERE character_id = $1->>'character_id' AND paid_ms IS NULL
							AND id IN (SELECT jsonb_array_elements_text($1->'ids'))`,
						args: { character_id: c.id, ids: unique, now: call.now },
						min_rows: unique.length,
						reason: 'challan_not_found',
					},
				],
				entries: sinkCash(c.id, total, payFrom),
				result: { total, paid: unique },
			};
		},
		(r) => {
			const paid = (r.result['paid'] as string[]) || [];
			const rows = call.db.query(`SELECT ${CHALLAN_COLS} FROM challans WHERE id IN (SELECT jsonb_array_elements_text($1::jsonb))`, [JSON.stringify(paid)]);
			return { wallet: walletAfter(call, c, r), challans: rows.map((x) => challanView(x, call.now)), total: r.result['total'] };
		},
	);
}

function licenceGrant(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const cls = reqId(req, 'licence_class');
	const kind = reqEnum(req, 'kind', ['learner', 'full'] as const);
	if (!C.vehicles.licence_classes.some((l) => l.id === cls)) fail('bad_payload', 'licence_class');
	const state = licenceState(call.db, c.id, call.now);
	const held = state.classes.find((x) => x.licence_class === cls);
	if (kind === 'learner' && held) fail('already_owned');
	if (kind === 'full') {
		if (!held) fail('licence_not_held', 'a learner licence comes first');
		if (held.kind === 'full') fail('already_owned');
	}
	// The game server only asks after a passed test, so the pass is kept even when the licence cannot be issued yet.
	call.db.exec('INSERT INTO licence_passes (character_id, licence_class, kind, passed_ms) VALUES ($1, $2, $3, $4) ON CONFLICT (character_id, licence_class, kind) DO NOTHING', [c.id, cls, kind, call.now]);
	return issueLicence(call, c, cls, kind, req);
}

/** The RTO counter: issues the licence for the oldest test passed but not collected. */
function licenceCollect(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const pass = one(call.db, 'SELECT licence_class, kind FROM licence_passes WHERE character_id = $1 ORDER BY passed_ms, kind DESC LIMIT 1', [c.id]);
	if (!pass) return fail('nothing_due');
	return issueLicence(call, c, str(pass, 'licence_class'), str(pass, 'kind'), req);
}

function issueLicence(call: Call, c: Character, cls: string, kind: string, req: Payload): { [k: string]: unknown } {
	if (licenceState(call.db, c.id, call.now).status === 'suspended') fail('licence_suspended');
	const receipt = kind === 'learner' ? 'doc_learner_licence' : 'doc_licence_issue';
	const given = req['idempotency_key'] === undefined ? null : reqIdempotencyKey(req);
	const key = scopedKey('srv', 'srv_licence_grant', given || `${c.id}:${cls}:${kind}`);
	runIdempotent(
		call.db,
		call.now,
		key,
		() => ({
			reason: 'licence_grant',
			ref: { character_id: c.id, licence_class: cls, kind },
			items: [{ character_id: c.id, item_id: receipt, delta: -1 }],
			actions: [
				{
					sql: `INSERT INTO licences (character_id, licence_class, kind, issued_ms) VALUES ($1->>'character_id', $1->>'cls', $1->>'kind', ($1->>'now')::bigint)
						ON CONFLICT (character_id, licence_class) DO UPDATE SET kind = EXCLUDED.kind, issued_ms = EXCLUDED.issued_ms`,
					args: { character_id: c.id, cls, kind, now: call.now },
				},
				{
					sql: `DELETE FROM licence_passes WHERE character_id = $1->>'character_id' AND licence_class = $1->>'cls' AND kind = $1->>'kind'`,
					args: { character_id: c.id, cls, kind },
				},
			],
		}),
		() => ({}),
	);
	return { licence_class: cls, kind, licence: licenceState(call.db, c.id, call.now) };
}

function arrestRecord(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const charges = reqStringArray(req, 'charges', 1, 20, 64);
	for (const ch of charges) if (!crime(ch)) fail('crime_not_found', ch);
	const level = reqInt(req, 'fir_level', 1, 5);
	const lvl = firLevel(level);
	if (!lvl) return fail('bad_payload', 'fir_level');
	const officer = reqString(req, 'arresting_officer', 80);
	let officerUser = '';
	if (officer !== 'npc_police') {
		const m = membership(call.db, officer);
		if (!m || m.faction_id !== 'police') fail('not_police', 'arresting officer is not police');
		officerUser = requireCharacter(call.db, officer).user_id;
	}
	const warrant = optId(req, 'warrant_id');
	const bailPrice = lvl.bail_item ? price(lvl.bail_item) : undefined;
	const bail = bailPrice ? bailPrice.price || 0 : 0;
	const given = req['idempotency_key'] === undefined ? null : reqIdempotencyKey(req);
	const id = call.nk.uuidv4();
	const key = scopedKey('srv', 'srv_arrest_record', given || id);
	const out = runIdempotent(
		call.db,
		call.now,
		key,
		() => ({
			reason: 'arrest_record',
			ref: { character_id: c.id, fir_level: level },
			actions: [
				{
					// A new arrest supersedes an earlier open case.
					sql: `UPDATE criminal_records SET status = 'served', closed_ms = ($1->>'now')::bigint WHERE character_id = $1->>'character_id' AND status = 'open'`,
					args: { character_id: c.id, now: call.now },
				},
				{
					sql: `INSERT INTO criminal_records (id, character_id, charges, fir_level, arresting_officer, warrant_id, bail_item, bail_amount, jail_minutes, status, created_ms)
						VALUES ($1->>'id', $1->>'character_id', $1->'charges', ($1->>'level')::int, $1->>'officer', nullif($1->>'warrant', ''),
							nullif($1->>'bail_item', ''), ($1->>'bail')::bigint, ($1->>'jail')::int, 'open', ($1->>'now')::bigint)`,
					args: { id, character_id: c.id, charges, level, officer, warrant: warrant || '', bail_item: lvl.bail_item || '', bail, jail: lvl.jail_minutes, now: call.now },
				},
			],
			result: { record_id: id, bail_amount: bail, bail_available: !!lvl.bail_item, jail_minutes: lvl.jail_minutes },
		}),
		(r) => r.result,
	);
	if (officerUser) writeMilestone(call.db, officerUser, 'first_arrest_made', call.now);
	return out;
}

function openRecord(call: Call, characterId: string): { [k: string]: unknown } | null {
	return one(
		call.db,
		"SELECT id, fir_level, bail_item, bail_amount, jail_minutes, jail_minutes_skipped FROM criminal_records WHERE character_id = $1 AND status = 'open' ORDER BY created_ms DESC LIMIT 1",
		[characterId],
	);
}

function bailPay(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const key = scopedKey('srv', 'srv_bail_pay', reqIdempotencyKey(req));
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const rec = openRecord(call, c.id);
			if (!rec) return fail('record_not_found');
			const item = str(rec, 'bail_item');
			if (!item) return fail('no_bail');
			const p = price(item);
			const amount = p ? p.price || 0 : num(rec, 'bail_amount');
			// Bail is paid from Cash first, then the bank.
			const cash = Math.min(amount, balanceOf(call.db, 'character', c.id, 'cash'));
			const bank = amount - cash;
			const entries: Entry[] = sinkCash(c.id, cash, 'cash').concat(sinkCash(c.id, bank, 'bank'));
			return {
				reason: 'bail',
				ref: { character_id: c.id, record_id: str(rec, 'id'), amount },
				actions: [
					{
						sql: `UPDATE criminal_records SET status = 'bailed', closed_ms = ($1->>'now')::bigint WHERE id = $1->>'id' AND status = 'open'`,
						args: { id: str(rec, 'id'), now: call.now },
						min_rows: 1,
						reason: 'record_not_found',
					},
				],
				entries,
				result: { record_id: str(rec, 'id'), amount },
			};
		},
		(r) => ({ wallet: walletAfter(call, c, r), record_id: r.result['record_id'], amount: r.result['amount'], released: true }),
	);
}

function jailRelease(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const n = call.db.exec("UPDATE criminal_records SET status = 'served', closed_ms = $2 WHERE character_id = $1 AND status = 'open'", [c.id, call.now]);
	if (n === 0) fail('record_not_found');
	return { released: true };
}

const MAX_CONDITION_BYTES = 4 * 1024;

/** Fuel and damage, saved when the vehicle is parked. Only the owner's vehicle can be written. */
function vehicleSave(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const text = JSON.stringify(reqObject(req, 'condition'));
	if (text.length > MAX_CONDITION_BYTES) fail('bad_payload', 'condition too large');
	const n = call.db.exec('UPDATE owned_vehicles SET condition = $3::jsonb WHERE id = $1 AND character_id = $2', [reqId(req, 'vehicle_id'), c.id, text]);
	if (n === 0) fail('vehicle_not_found');
	return { saved: true };
}

function vehicleDocuments(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const vehicleId = reqId(req, 'vehicle_id');
	const v = one(call.db, 'SELECT id, character_id, vehicle_row, plate, registered_ms, insurance_until_ms, puc_until_ms, condition::text AS condition FROM owned_vehicles WHERE id = $1', [vehicleId]);
	const lic = licenceState(call.db, c.id, call.now);
	const unpaid = num(one(call.db, 'SELECT count(*)::int AS n FROM challans WHERE character_id = $1 AND paid_ms IS NULL', [c.id]), 'n');
	if (!v) {
		return { vehicle: null, registered: false, licence: lic, unpaid_challans: unpaid };
	}
	const row = vehicle(str(v, 'vehicle_row'));
	const ins = num(v, 'insurance_until_ms');
	const puc = num(v, 'puc_until_ms');
	const cls = row ? row.licence : '';
	return {
		vehicle: { id: str(v, 'id'), vehicle_row: str(v, 'vehicle_row'), plate: str(v, 'plate'), class: row ? row.class : null },
		registered: true,
		driver_is_owner: str(v, 'character_id') === c.id,
		condition: json(v, 'condition', {}),
		registration: { valid: true, registered_ms: num(v, 'registered_ms') },
		insurance: { required: !!(row && row.insurance_item), valid: ins > call.now, expires_ms: ins || null },
		puc: { required: !!(row && row.puc_item), valid: puc > call.now, expires_ms: puc || null },
		licence: lic,
		licence_class_required: cls,
		licence_ok: hasLicence(lic, cls, true),
		learner_only: hasLicence(lic, cls, true) && !hasLicence(lic, cls, false),
		unpaid_challans: unpaid,
	};
}

function sameServer(chars: Character[]): string {
	const s = chars[0].server_id;
	for (const c of chars) if (c.server_id !== s) fail('bad_payload', 'characters are on different servers');
	return s;
}

function cooldownAction(serverId: string, target: string, now: number, until: number) {
	return {
		sql: `INSERT INTO robbery_cooldowns (server_id, target_id, available_after_ms) VALUES ($1->>'server_id', $1->>'target', ($1->>'until')::bigint)
			ON CONFLICT (server_id, target_id) DO UPDATE SET available_after_ms = EXCLUDED.available_after_ms
			WHERE robbery_cooldowns.available_after_ms <= ($1->>'now')::bigint`,
		args: { server_id: serverId, target, now, until },
		min_rows: 1,
		reason: 'cooldown' as const,
	};
}

/** Splits loot equally; the remainder rupees go to the first members so the total is exact. */
export function splitLoot(total: number, n: number): number[] {
	const each = Math.floor(total / n);
	const out: number[] = [];
	for (let i = 0; i < n; i++) out.push(each + (i < total - each * n ? 1 : 0));
	return out;
}

function robberyPayout(call: Call, req: Payload): { [k: string]: unknown } {
	const ids = reqStringArray(req, 'character_ids', 1, 6, 80);
	const unique = ids.filter((v, i) => ids.indexOf(v) === i);
	const stage = reqId(req, 'stage_completed');
	const shopId = optId(req, 'shop_id');
	const heistId = optId(req, 'heist_id');
	if ((shopId ? 1 : 0) + (heistId ? 1 : 0) !== 1) fail('bad_payload', 'exactly one of shop_id or heist_id');
	const key = scopedKey('srv', 'srv_robbery_payout', reqIdempotencyKey(req));
	const paid = runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const crew = unique.map((id) => requireCharacter(call.db, id));
			const serverId = sameServer(crew);
			let total: number;
			let target: string;
			let cooldownMs: number;
			if (shopId) {
				const s = shop(shopId);
				if (!s) return fail('shop_not_found');
				if (!s.robbable || !s.till_cash) return fail('not_robbable');
				if (stage !== 'till' && stage !== 'complete') fail('stage_incomplete');
				total = randomInt(s.till_cash[0], s.till_cash[1]);
				target = s.id;
				cooldownMs = gameDaysToMs(shopRobberyCooldownGameDays());
			} else {
				const h = heist(heistId!);
				if (!h) return fail('heist_not_found');
				if (crew.length < h.crew_min || crew.length > h.crew_max) fail('crew_size', `${h.crew_min}-${h.crew_max}`);
				for (const m of crew) if (m.level < h.min_crew_level) fail('level_too_low', `crew needs level ${h.min_crew_level}`);
				// Loot is only carried away when the final stage (the getaway) is completed.
				if (stage !== h.stages[h.stages.length - 1]) fail('stage_incomplete');
				total = randomInt(h.loot_cash[0], h.loot_cash[1]);
				target = h.id;
				cooldownMs = gameDaysToMs(h.cooldown_game_days);
			}
			const shares = splitLoot(total, crew.length);
			let entries: Entry[] = [];
			crew.forEach((m, i) => {
				entries = entries.concat(mintCash(m.id, shares[i]));
			});
			return {
				reason: shopId ? 'robbery_till' : 'heist_loot',
				ref: { target, server_id: serverId, total, crew: crew.map((m) => m.id) },
				actions: [cooldownAction(serverId, target, call.now, call.now + cooldownMs)],
				entries,
				result: { total, shares: crew.map((m, i) => ({ character_id: m.id, amount: shares[i] })), cooldown_until: call.now + cooldownMs },
			};
		},
		(r) => r.result,
	);
	if (heistId) for (const id of unique) writeMilestone(call.db, requireCharacter(call.db, id).user_id, 'first_heist', call.now);
	return paid;
}

function heatEvent(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	// {kind:"crime", crime_id} names a crime; a bare crime id as the kind means the same.
	const given = reqId(req, 'kind');
	const kind = given === 'crime' ? reqId(req, 'crime_id') : given;
	const ref = optString(req, 'ref', 200) || '';
	const rpContext = optBool(req, 'rp_context', false);
	let street = 0;
	let civic = 0;
	let flag = false;
	if (kind === 'random_killing') {
		street = C.wanted.random_killing.street_rep_penalty;
		flag = C.wanted.random_killing.auto_flag_moderation;
	} else if (kind === 'hit_validation') {
		// The game server keeps refusing this player's shots: moderators look at it, reputation does not move.
		// One open automatic report is enough, however many shots follow.
		flag = !one(call.db, "SELECT 1 AS x FROM reports WHERE target_user_id = $1 AND reporter_user_id = 'system' AND reason = 'cheating' AND status = 'open'", [c.user_id]);
	} else {
		const cr = crime(kind);
		if (!cr) return fail('crime_not_found', kind);
		street = cr.street_rep;
		civic = cr.civic_rep;
		flag = !!cr.flags_moderation_review_if_no_rp_context && !rpContext;
	}
	const prog = C.economy.progression;
	const row = one(
		call.db,
		`UPDATE characters SET street_rep = greatest($2::int, least($3::int, street_rep + $4::int)), civic_rep = greatest($2::int, least($3::int, civic_rep + $5::int))
		 WHERE id = $1 RETURNING street_rep, civic_rep`,
		[c.id, prog.reputation_min, prog.reputation_max, street, civic],
	);
	call.db.exec('INSERT INTO heat_events (character_id, kind, street_rep_delta, flagged, created_ms) VALUES ($1, $2, $3, $4, $5)', [c.id, kind, street, flag, call.now]);
	let reportId: string | null = null;
	if (flag) {
		// An automatic report puts the player in the moderation review queue (docs/01, random killing).
		reportId = call.nk.uuidv4();
		call.db.exec(
			`INSERT INTO reports (id, reporter_user_id, target_user_id, reason, details, status, created_ms)
			 VALUES ($1, 'system', $2, $3, $4, 'open', $5)`,
			[reportId, c.user_id, kind === 'hit_validation' ? 'cheating' : 'random_killing', `auto: ${kind} by character ${c.id}${ref ? ` (${ref})` : ''}`, call.now],
		);
	}
	return { street_rep: num(row, 'street_rep'), civic_rep: num(row, 'civic_rep'), flagged: flag, report_id: reportId };
}

export function rpcSrvChallanIssue(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_challan_issue', ctx, logger, nk, payload, challanIssue);
}
export function rpcChallanList(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('challan_list', ctx, logger, nk, payload, challanList);
}
export function rpcChallanPay(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('challan_pay', ctx, logger, nk, payload, challanPay);
}
export function rpcSrvLicenceGrant(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_licence_grant', ctx, logger, nk, payload, licenceGrant);
}
export function rpcSrvLicenceCollect(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_licence_collect', ctx, logger, nk, payload, licenceCollect);
}
export function rpcSrvVehicleSave(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_vehicle_save', ctx, logger, nk, payload, vehicleSave);
}
export function rpcSrvArrestRecord(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_arrest_record', ctx, logger, nk, payload, arrestRecord);
}
export function rpcSrvBailPay(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_bail_pay', ctx, logger, nk, payload, bailPay);
}
export function rpcSrvJailRelease(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_jail_release', ctx, logger, nk, payload, jailRelease);
}
export function rpcSrvVehicleDocuments(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_vehicle_documents', ctx, logger, nk, payload, vehicleDocuments);
}
export function rpcSrvRobberyPayout(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_robbery_payout', ctx, logger, nk, payload, robberyPayout);
}
export function rpcSrvHeatEvent(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_heat_event', ctx, logger, nk, payload, heatEvent);
}

