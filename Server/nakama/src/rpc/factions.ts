// Factions: City Police (20 seats) and two gangs (15 each) per city server, ranks 1-10,
// applications reviewed by rank 8+, duty status, and a shared faction bank in the ledger.
import { Call, clientRpc, serverRpc } from '../handler';
import { num, numOrNull, one, str } from '../db';
import { fail } from '../errors';
import { Payload, optInt, reqBool, reqId, reqIdempotencyKey, reqInt } from '../validate';
import { Entry, runIdempotent, scopedKey, charEntry } from '../ledger';
import { Character, membership, requireCharacter, requireOwnCharacter } from '../repo';
import { C } from '../domain/content';
import { requireOnlineCity } from './campaign';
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
	requireOnlineCity(call.db, call.userId);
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
					sql: `INSERT INTO faction_log (server_id, faction_id, actor_id, target_id, action, new_rank, created_ms)
						VALUES ($1->>'server_id', $1->>'faction_id', $1->>'by', $1->>'target', 'join', 1, ($1->>'now')::bigint)`,
					args: { server_id: r.c.server_id, faction_id: f.id, by: r.c.id, target: applicant, now: call.now },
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
	const n = call.db.exec(
		`WITH gone AS (DELETE FROM faction_members WHERE character_id = $1 RETURNING server_id, faction_id, rank)
		 INSERT INTO faction_log (server_id, faction_id, actor_id, target_id, action, old_rank, created_ms) SELECT server_id, faction_id, $1, $1, 'leave', rank, $2 FROM gone`,
		[c.id, call.now],
	);
	if (n === 0) fail('not_member');
	return {};
}

/** A member of the caller's own faction and server whose rank is below the caller's. Nobody manages an equal. */
function subordinate(call: Call, req: Payload): { r: { c: Character; factionId: string; rank: number }; target: string; rank: number } {
	const r = reviewer(call, reqId(req, 'character_id'));
	const target = reqId(req, 'target_character_id');
	const m = membership(call.db, target);
	if (!m || m.faction_id !== r.factionId || m.server_id !== r.c.server_id) return fail('not_member');
	if (m.rank >= r.rank) fail('rank_too_low');
	return { r, target, rank: m.rank };
}

/** Promotes or demotes. The change and its log line are one statement, so neither can exist without the other. */
function promote(call: Call, req: Payload): { [k: string]: unknown } {
	const rank = reqInt(req, 'rank', 1, MAX_RANK);
	const s = subordinate(call, req);
	// Leaders hand out ranks below their own only.
	if (rank >= s.r.rank) fail('rank_too_low');
	if (rank === s.rank) return { member: memberView(call, s.target) };
	const n = call.db.exec(
		`WITH changed AS (UPDATE faction_members SET rank = $2 WHERE character_id = $1 AND faction_id = $3 AND rank = $4 RETURNING server_id, faction_id)
		 INSERT INTO faction_log (server_id, faction_id, actor_id, target_id, action, old_rank, new_rank, created_ms)
		 SELECT server_id, faction_id, $5, $1, $6, $4, $2, $7 FROM changed`,
		[s.target, rank, s.r.factionId, s.rank, s.r.c.id, rank > s.rank ? 'promote' : 'demote', call.now],
	);
	// Someone else changed this member between the check and the write.
	if (n === 0) fail('conflict');
	return { member: memberView(call, s.target) };
}

function removeMember(call: Call, req: Payload): { [k: string]: unknown } {
	const s = subordinate(call, req);
	const n = call.db.exec(
		`WITH gone AS (DELETE FROM faction_members WHERE character_id = $1 AND faction_id = $2 AND rank = $3 RETURNING server_id, faction_id)
		 INSERT INTO faction_log (server_id, faction_id, actor_id, target_id, action, old_rank, created_ms) SELECT server_id, faction_id, $4, $1, 'remove', $3, $5 FROM gone`,
		[s.target, s.r.factionId, s.rank, s.r.c.id, call.now],
	);
	if (n === 0) fail('conflict');
	return { removed: s.target };
}

/** Every member may see who is in the faction. */
function members(call: Call, req: Payload): { [k: string]: unknown } {
	const c = requireOwnCharacter(call.db, call.userId, reqId(req, 'character_id'));
	const m = membership(call.db, c.id);
	if (!m) return fail('not_member');
	const rows = call.db.query(
		`SELECT m.character_id, c.name, c.level, m.rank, m.on_duty, m.joined_ms FROM faction_members m JOIN characters c ON c.id = m.character_id
		 WHERE m.server_id = $1 AND m.faction_id = $2 ORDER BY m.rank DESC, c.name`,
		[m.server_id, m.faction_id],
	);
	return {
		members: rows.map((x) => ({
			character_id: str(x, 'character_id'),
			name: str(x, 'name'),
			level: num(x, 'level'),
			rank: num(x, 'rank'),
			on_duty: x['on_duty'] === true,
			joined_ms: num(x, 'joined_ms'),
		})),
		seats: faction(call, m.faction_id).seats,
		my_rank: m.rank,
		can_manage: m.rank >= REVIEW_RANK,
	};
}

/** The audit log, newest first, for the ranks that can act. Names come from the characters as they are now. */
function logList(call: Call, req: Payload): { [k: string]: unknown } {
	const r = reviewer(call, reqId(req, 'character_id'));
	const before = optInt(req, 'before_id', 1, Number.MAX_SAFE_INTEGER);
	const rows = call.db.query(
		`SELECT l.id, l.action, l.old_rank, l.new_rank, l.created_ms, coalesce(a.name, '') AS actor, coalesce(t.name, '') AS target FROM faction_log l
		 LEFT JOIN characters a ON a.id = l.actor_id LEFT JOIN characters t ON t.id = l.target_id
		 WHERE l.server_id = $1 AND l.faction_id = $2 AND ($3::bigint IS NULL OR l.id < $3::bigint) ORDER BY l.id DESC LIMIT 50`,
		[r.c.server_id, r.factionId, before],
	);
	return {
		log: rows.map((x) => ({
			id: num(x, 'id'),
			action: str(x, 'action'),
			actor: str(x, 'actor'),
			target: str(x, 'target'),
			old_rank: numOrNull(x, 'old_rank'),
			new_rank: numOrNull(x, 'new_rank'),
			created_ms: num(x, 'created_ms'),
		})),
	};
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
	call.db.exec(
		"INSERT INTO faction_log (server_id, faction_id, target_id, action, old_rank, new_rank, created_ms) VALUES ($1, $2, $3, 'set_rank', $4, $5, $6)",
		[c.server_id, f.id, c.id, existing ? existing.rank : null, rank, call.now],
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
export function rpcFactionRemove(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('faction_remove', ctx, logger, nk, payload, removeMember);
}
export function rpcFactionMembers(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('faction_members', ctx, logger, nk, payload, members);
}
export function rpcFactionLog(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('faction_log', ctx, logger, nk, payload, logList);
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

