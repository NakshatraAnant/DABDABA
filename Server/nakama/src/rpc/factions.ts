// Factions: City Police (20 seats) and two gangs (15 each) per city server, ranks 1-10,
// applications reviewed by rank 8+, duty status, and a shared faction bank in the ledger.
import { Call, clientRpc, serverRpc } from '../handler';
import { num, one, str } from '../db';
import { fail } from '../errors';
import { Payload, reqBool, reqId, reqIdempotencyKey, reqInt } from '../validate';
import { Entry, runIdempotent, scopedKey, charEntry } from '../ledger';
import { Character, membership, requireCharacter, requireOwnCharacter } from '../repo';
import { C } from '../domain/content';
import { walletAfter } from './wallet';

export const REVIEW_RANK = 8;
const MAX_RANK = 10;

interface FactionRow {
	id: string;
	kind: string;
	display_name: string;
	seats: number;
	min_level: number;
}

function faction(call: Call, id: string): FactionRow {
	const r = one(call.db, 'SELECT id, kind, display_name, seats, min_level FROM factions WHERE id = $1 AND active', [id]);
	if (!r) return fail('faction_not_found');
	return { id: str(r, 'id'), kind: str(r, 'kind'), display_name: str(r, 'display_name'), seats: num(r, 'seats'), min_level: num(r, 'min_level') };
}

function seatsTaken(call: Call, serverId: string, factionId: string): number {
	return num(one(call.db, 'SELECT count(*)::int AS n FROM faction_members WHERE server_id = $1 AND faction_id = $2', [serverId, factionId]), 'n');
}

/** Extra requirements per faction: police use the constable job's civic-reputation floor and a clean record. */
function requirementsProblem(call: Call, c: Character, f: FactionRow): string | null {
	if (c.level < f.min_level) return `level_${f.min_level}`;
	if (f.id === 'police') {
		const constable = C.jobs.jobs.find((j) => j.requires.faction === 'police');
		const civicMin = constable && typeof constable.requires.civic_rep_min === 'number' ? constable.requires.civic_rep_min : 0;
		if (c.civic_rep < civicMin) return 'civic_rep';
		if (one(call.db, "SELECT 1 AS o FROM criminal_records WHERE character_id = $1 AND status = 'open'", [c.id])) return 'open_case';
	}
	return null;
}

function memberView(call: Call, characterId: string): { [k: string]: unknown } | null {
	const m = membership(call.db, characterId);
	return m ? { character_id: characterId, faction_id: m.faction_id, server_id: m.server_id, rank: m.rank, on_duty: m.on_duty, joined_ms: m.joined_ms } : null;
}

function apply(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const f = faction(call, reqId(req, 'faction_id'));
	if (membership(call.db, c.id)) fail('already_in_faction');
	const problem = requirementsProblem(call, c, f);
	if (problem) fail('requirements_not_met', problem);
	if (seatsTaken(call, c.server_id, f.id) >= f.seats) fail('faction_full');
	if (one(call.db, "SELECT 1 AS p FROM faction_applications WHERE character_id = $1 AND status = 'pending'", [c.id])) fail('application_pending');
	const id = call.nk.uuidv4();
	call.db.exec("INSERT INTO faction_applications (id, character_id, faction_id, server_id, status, created_ms) VALUES ($1, $2, $3, $4, 'pending', $5)", [
		id,
		c.id,
		f.id,
		c.server_id,
		call.now,
	]);
	return { application: { id, faction_id: f.id, status: 'pending', created_ms: call.now } };
}

function reviewer(call: Call, characterId: string): { c: Character; factionId: string; rank: number } {
	const c = requireOwnCharacter(call.db, call.userId, characterId);
	const m = membership(call.db, c.id);
	if (!m) return fail('not_member');
	if (m.rank < REVIEW_RANK) fail('rank_too_low');
	return { c, factionId: m.faction_id, rank: m.rank };
}

function applications(call: Call, req: Payload): { [k: string]: unknown } {
	const r = reviewer(call, reqId(req, 'character_id'));
	const rows = call.db.query(
		`SELECT a.id, a.character_id, a.created_ms, c.name, c.level, c.civic_rep, c.street_rep FROM faction_applications a
		 JOIN characters c ON c.id = a.character_id
		 WHERE a.faction_id = $1 AND a.server_id = $2 AND a.status = 'pending' ORDER BY a.created_ms`,
		[r.factionId, r.c.server_id],
	);
	return {
		applications: rows.map((a) => ({
			id: str(a, 'id'),
			character_id: str(a, 'character_id'),
			name: str(a, 'name'),
			level: num(a, 'level'),
			civic_rep: num(a, 'civic_rep'),
			street_rep: num(a, 'street_rep'),
			created_ms: num(a, 'created_ms'),
		})),
		seats_taken: seatsTaken(call, r.c.server_id, r.factionId),
	};
}

function review(call: Call, req: Payload): { [k: string]: unknown } {
	const r = reviewer(call, reqId(req, 'character_id'));
	const appId = reqId(req, 'application_id');
	const approve = reqBool(req, 'approve');
	const a = one(call.db, "SELECT id, character_id, faction_id, server_id FROM faction_applications WHERE id = $1 AND status = 'pending'", [appId]);
	if (!a || str(a, 'faction_id') !== r.factionId || str(a, 'server_id') !== r.c.server_id) return fail('application_not_found');
	const applicant = str(a, 'character_id');
	if (!approve) {
		call.db.exec("UPDATE faction_applications SET status = 'rejected', reviewed_by = $2, reviewed_ms = $3 WHERE id = $1", [appId, r.c.id, call.now]);
		return { member: null, application: { id: appId, status: 'rejected' } };
	}
	const f = faction(call, r.factionId);
	runIdempotent(
		call.db,
		call.now,
		`faction_review:${appId}`,
		() => ({
			reason: 'faction_join',
			ref: { application_id: appId, faction_id: f.id },
			actions: [
				{
					// The seat count is checked in the same statement that takes the seat.
					sql: `INSERT INTO faction_members (character_id, faction_id, server_id, rank, joined_ms)
						SELECT $1->>'character_id', $1->>'faction_id', $1->>'server_id', 1, ($1->>'now')::bigint
						WHERE (SELECT count(*) FROM faction_members WHERE server_id = $1->>'server_id' AND faction_id = $1->>'faction_id') < ($1->>'seats')::int`,
					args: { character_id: applicant, faction_id: f.id, server_id: r.c.server_id, now: call.now, seats: f.seats },
					min_rows: 1,
					reason: 'faction_full',
					conflict: 'already_in_faction',
				},
				{
					sql: `UPDATE faction_applications SET status = 'approved', reviewed_by = $1->>'by', reviewed_ms = ($1->>'now')::bigint WHERE id = $1->>'id' AND status = 'pending'`,
					args: { id: appId, by: r.c.id, now: call.now },
					min_rows: 1,
					reason: 'application_not_found',
				},
			],
		}),
		() => ({}),
	);
	return { member: memberView(call, applicant) };
}

function leave(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const n = call.db.exec('DELETE FROM faction_members WHERE character_id = $1', [c.id]);
	if (n === 0) fail('not_member');
	return {};
}

function promote(call: Call, req: Payload): { [k: string]: unknown } {
	const r = reviewer(call, reqId(req, 'character_id'));
	const target = reqId(req, 'target_character_id');
	const rank = reqInt(req, 'rank', 1, MAX_RANK);
	const m = membership(call.db, target);
	if (!m || m.faction_id !== r.factionId || m.server_id !== r.c.server_id) return fail('not_member');
	// Leaders manage ranks below their own only.
	if (rank >= r.rank || m.rank >= r.rank) fail('rank_too_low');
	call.db.exec('UPDATE faction_members SET rank = $2 WHERE character_id = $1', [target, rank]);
	return { member: memberView(call, target) };
}

export function factionOwnerId(serverId: string, factionId: string): string {
	return `${serverId}:${factionId}`;
}

function bankMove(call: Call, req: Payload, direction: 'deposit' | 'withdraw'): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const amount = reqInt(req, 'amount', 1, 1000000000);
	const rpc = `faction_bank_${direction}`;
	const key = scopedKey(call.userId, rpc, reqIdempotencyKey(req));
	let owner = '';
	return runIdempotent(
		call.db,
		call.now,
		key,
		() => {
			const m = membership(call.db, c.id);
			if (!m) return fail('not_member');
			if (direction === 'withdraw' && m.rank < REVIEW_RANK) fail('rank_too_low');
			owner = factionOwnerId(m.server_id, m.faction_id);
			const sign = direction === 'deposit' ? 1 : -1;
			const entries: Entry[] = [charEntry(c.id, 'bank', -sign * amount), { owner_kind: 'faction', owner_id: owner, currency: 'bank', delta: sign * amount }];
			return { reason: rpc, ref: { character_id: c.id, faction: owner, amount }, entries, result: { faction_owner: owner } };
		},
		(r) => {
			const fo = String(r.result['faction_owner'] || owner);
			const fb = r.balances.find((b) => b.owner_kind === 'faction' && b.owner_id === fo);
			return { wallet: walletAfter(call, c, r), faction_bank: fb ? fb.balance : 0 };
		},
	);
}

function duty(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const on = reqBool(req, 'on_duty');
	const n = call.db.exec(
		'UPDATE faction_members SET on_duty = $2, duty_since_ms = CASE WHEN $2::boolean THEN $3::bigint ELSE 0 END WHERE character_id = $1',
		[c.id, on, call.now],
	);
	if (n === 0) fail('not_member');
	const onDuty = num(one(call.db, 'SELECT count(*)::int AS n FROM faction_members m WHERE server_id = $1 AND faction_id = (SELECT faction_id FROM faction_members WHERE character_id = $2) AND on_duty', [c.server_id, c.id]), 'n');
	return { member: memberView(call, c.id), on_duty_count: onDuty };
}

/** Operations tool: seat a founding leader or set any rank (http key only). */
function setRank(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireCharacter(call.db, reqId(req, 'character_id'));
	const f = faction(call, reqId(req, 'faction_id'));
	const rank = reqInt(req, 'rank', 1, MAX_RANK);
	const existing = membership(call.db, c.id);
	if (existing && existing.faction_id !== f.id) fail('already_in_faction');
	if (!existing && seatsTaken(call, c.server_id, f.id) >= f.seats) fail('faction_full');
	call.db.exec(
		`INSERT INTO faction_members (character_id, faction_id, server_id, rank, joined_ms) VALUES ($1, $2, $3, $4, $5)
		 ON CONFLICT (character_id) DO UPDATE SET rank = EXCLUDED.rank`,
		[c.id, f.id, c.server_id, rank, call.now],
	);
	return { member: memberView(call, c.id) };
}

export function rpcFactionApply(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('faction_apply', ctx, logger, nk, payload, apply);
}
export function rpcFactionApplications(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('faction_applications', ctx, logger, nk, payload, applications);
}
export function rpcFactionReview(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('faction_review', ctx, logger, nk, payload, review);
}
export function rpcFactionLeave(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('faction_leave', ctx, logger, nk, payload, leave);
}
export function rpcFactionPromote(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('faction_promote', ctx, logger, nk, payload, promote);
}
export function rpcFactionBankDeposit(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('faction_bank_deposit', ctx, logger, nk, payload, (call, req) => bankMove(call, req, 'deposit'));
}
export function rpcFactionBankWithdraw(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('faction_bank_withdraw', ctx, logger, nk, payload, (call, req) => bankMove(call, req, 'withdraw'));
}
export function rpcSrvFactionDuty(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_faction_duty', ctx, logger, nk, payload, duty);
}
export function rpcSrvFactionSetRank(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_faction_set_rank', ctx, logger, nk, payload, setRank);
}

