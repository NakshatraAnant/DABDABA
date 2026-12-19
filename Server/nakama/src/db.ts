// Thin wrapper over nk.sqlQuery / nk.sqlExec. Every value read back is normalised (bigint to number,
// JSON text to objects) so the rest of the module never depends on driver details. Queries select
// only text, integers, booleans and `jsonb::text`, which every Nakama version returns the same way.
import { DabdabaError, fromDbError } from './errors';

export type Row = { [column: string]: unknown };

export interface Db {
	query(sql: string, params?: unknown[]): Row[];
	exec(sql: string, params?: unknown[]): number;
}

function normalise(row: Row): Row {
	const out: Row = {};
	for (const key of Object.keys(row)) {
		const v = row[key];
		out[key] = typeof v === 'bigint' ? Number(v) : v;
	}
	return out;
}

export function nkDb(nk: nkruntime.Nakama): Db {
	return {
		query(sql: string, params: unknown[] = []): Row[] {
			try {
				return nk.sqlQuery(sql, params).map(normalise);
			} catch (err) {
				throw fromDbError(err) || err;
			}
		},
		exec(sql: string, params: unknown[] = []): number {
			try {
				const r = nk.sqlExec(sql, params);
				return r && typeof r.rowsAffected === 'number' ? r.rowsAffected : 0;
			} catch (err) {
				throw fromDbError(err) || err;
			}
		},
	};
}

export function one(db: Db, sql: string, params: unknown[] = []): Row | null {
	const rows = db.query(sql, params);
	return rows.length > 0 ? rows[0] : null;
}

export function str(row: Row | null, key: string): string {
	const v = row ? row[key] : null;
	return v === null || v === undefined ? '' : String(v);
}

export function num(row: Row | null, key: string): number {
	const v = row ? row[key] : null;
	if (v === null || v === undefined || v === '') return 0;
	const n = Number(v);
	return isFinite(n) ? n : 0;
}

export function numOrNull(row: Row | null, key: string): number | null {
	const v = row ? row[key] : null;
	if (v === null || v === undefined) return null;
	const n = Number(v);
	return isFinite(n) ? n : null;
}

export function bool(row: Row | null, key: string): boolean {
	const v = row ? row[key] : null;
	return v === true || v === 't' || v === 'true' || v === 1;
}

export function json<T>(row: Row | null, key: string, fallback: T): T {
	const v = row ? row[key] : null;
	if (v === null || v === undefined) return fallback;
	if (typeof v === 'string') {
		try {
			return JSON.parse(v) as T;
		} catch (_e) {
			return fallback;
		}
	}
	return v as T;
}

export { DabdabaError };
