// Open police cases: each city server saves its whole case book and reads it back after a restart.
import { Call, serverRpc } from '../handler';
import { json, one } from '../db';
import { fail } from '../errors';
import { Payload, reqId, reqObject } from '../validate';

/** A full server has at most a few hundred live cases; anything larger is a bug, not a busy evening. */
export const MAX_BOOK_CHARS = 1000000;

function save(call: Call, req: Payload): { [k: string]: unknown } {
	const serverId = reqId(req, 'server_id');
	const book = JSON.stringify(reqObject(req, 'book'));
	if (book.length > MAX_BOOK_CHARS) fail('bad_payload');
	call.db.exec(
		`INSERT INTO police_case_books (server_id, book, updated_ms) VALUES ($1, $2::jsonb, $3)
		 ON CONFLICT (server_id) DO UPDATE SET book = EXCLUDED.book, updated_ms = EXCLUDED.updated_ms`,
		[serverId, book, call.now],
	);
	return {};
}

function load(call: Call, req: Payload): { [k: string]: unknown } {
	const row = one(call.db, 'SELECT book FROM police_case_books WHERE server_id = $1', [reqId(req, 'server_id')]);
	return { book: row ? json<{ [k: string]: unknown } | null>(row, 'book', null) : null };
}

export function rpcSrvCasesSave(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_cases_save', ctx, logger, nk, payload, save);
}
export function rpcSrvCasesLoad(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_cases_load', ctx, logger, nk, payload, load);
}
