// RPC wrappers. Client RPCs need a user session (ctx.userId); server RPCs (srv_*) are called by the
// dedicated server with the runtime http_key and refuse any call that carries a session (D-006).
// Both parse the payload, time the call, log one structured line, and turn DabdabaError into a
// Nakama error whose message is the stable reason string.
import { DabdabaError, Code, fromDbError } from './errors';
import { Db, nkDb, one } from './db';
import { Log, makeLog } from './log';
import { Payload, parsePayload } from './validate';
import { nowMs } from './clock';

export interface Call {
	ctx: nkruntime.Context;
	nk: nkruntime.Nakama;
	db: Db;
	log: Log;
	now: number;
	env: { [key: string]: string };
	userId: string;
	rpc: string;
}

export type Handler = (call: Call, req: Payload) => { [key: string]: unknown };

/** Errors Nakama understands: an object with a message and a gRPC code. */
interface NakamaError {
	message: string;
	code: number;
}

function toNakamaError(err: unknown, log: Log): NakamaError {
	const be = err instanceof DabdabaError ? err : fromDbError(err);
	if (be) {
		log.warn('rpc_rejected', { reason: be.reason, detail: be.detail || null });
		return { message: be.reason, code: be.code };
	}
	const msg = err instanceof Error ? err.message : String(err);
	log.error('rpc_failed', { detail: msg });
	return { message: 'internal', code: Code.INTERNAL };
}

function run(
	kind: 'client' | 'server',
	rpc: string,
	ctx: nkruntime.Context,
	logger: nkruntime.Logger,
	nk: nkruntime.Nakama,
	payload: string,
	handler: Handler,
	options: { allowBanned?: boolean },
): string {
	const started = nowMs();
	const userId = ctx.userId || '';
	const log = makeLog(logger, { rpc, kind, user: userId || null });
	try {
		if (kind === 'client' && !userId) throw new DabdabaError('session_required');
		if (kind === 'server' && userId) throw new DabdabaError('server_only');
		const db = nkDb(nk);
		if (kind === 'client' && !options.allowBanned && isBanned(db, userId, started)) throw new DabdabaError('banned');
		if (kind === 'client' && !options.allowBanned && isClosedForAge(db, userId)) throw new DabdabaError('below_minimum_age');
		const req = parsePayload(payload);
		const call: Call = { ctx, nk, db, log, now: started, env: ctx.env || {}, userId, rpc };
		const res = handler(call, req);
		log.info('rpc_ok', { ms: nowMs() - started });
		return JSON.stringify(res);
	} catch (err) {
		throw toNakamaError(err, log);
	}
}

export function isBanned(db: Db, userId: string, now: number): boolean {
	const row = one(db, 'SELECT 1 AS b FROM bans WHERE user_id = $1 AND (until_ms IS NULL OR until_ms > $2)', [userId, now]);
	return row !== null;
}

/** Accounts are 18+: an account Google Play reports as under 18 is closed, but its owner can still export or delete it. */
export function isClosedForAge(db: Db, userId: string): boolean {
	return one(db, 'SELECT 1 AS b FROM account_profiles WHERE user_id = $1 AND age_blocked', [userId]) !== null;
}

export function clientRpc(
	rpc: string,
	ctx: nkruntime.Context,
	logger: nkruntime.Logger,
	nk: nkruntime.Nakama,
	payload: string,
	handler: Handler,
	options: { allowBanned?: boolean } = {},
): string {
	return run('client', rpc, ctx, logger, nk, payload, handler, options);
}

export function serverRpc(
	rpc: string,
	ctx: nkruntime.Context,
	logger: nkruntime.Logger,
	nk: nkruntime.Nakama,
	payload: string,
	handler: Handler,
): string {
	return run('server', rpc, ctx, logger, nk, payload, handler, {});
}
