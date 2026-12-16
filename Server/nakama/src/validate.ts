// Request validation. Every RPC reads its payload through these helpers, so a missing or mistyped
// field always fails with `bad_payload` and the name of the field, never with a crash deeper in.
import { fail } from './errors';

export type Payload = { [key: string]: unknown };

export function parsePayload(raw: string | undefined | null): Payload {
	if (raw === undefined || raw === null || raw === '') return {};
	let v: unknown;
	try {
		v = JSON.parse(raw);
	} catch (_e) {
		return fail('bad_payload', 'payload is not JSON');
	}
	// Nakama's HTTP gateway without `unwrap` delivers a JSON string that itself holds the object.
	if (typeof v === 'string') return parsePayload(v);
	if (v === null || typeof v !== 'object' || Array.isArray(v)) return fail('bad_payload', 'payload must be an object');
	return v as Payload;
}

export function reqString(p: Payload, key: string, maxLen = 128): string {
	const v = p[key];
	if (typeof v !== 'string' || v.length === 0 || v.length > maxLen) return fail('bad_payload', key);
	return v;
}

export function optString(p: Payload, key: string, maxLen = 2000): string | null {
	const v = p[key];
	if (v === undefined || v === null || v === '') return null;
	if (typeof v !== 'string' || v.length > maxLen) return fail('bad_payload', key);
	return v;
}

export function reqInt(p: Payload, key: string, min: number, max: number): number {
	const v = p[key];
	if (typeof v !== 'number' || !isFinite(v) || Math.floor(v) !== v || v < min || v > max) return fail('bad_payload', key);
	return v;
}

export function optInt(p: Payload, key: string, min: number, max: number): number | null {
	if (p[key] === undefined || p[key] === null) return null;
	return reqInt(p, key, min, max);
}

export function reqNumber(p: Payload, key: string, min: number, max: number): number {
	const v = p[key];
	if (typeof v !== 'number' || !isFinite(v) || v < min || v > max) return fail('bad_payload', key);
	return v;
}

export function optNumber(p: Payload, key: string, min: number, max: number): number | null {
	if (p[key] === undefined || p[key] === null) return null;
	return reqNumber(p, key, min, max);
}

export function reqBool(p: Payload, key: string): boolean {
	const v = p[key];
	if (typeof v !== 'boolean') return fail('bad_payload', key);
	return v;
}

export function optBool(p: Payload, key: string, fallback: boolean): boolean {
	const v = p[key];
	if (v === undefined || v === null) return fallback;
	if (typeof v !== 'boolean') return fail('bad_payload', key);
	return v;
}

export function reqObject(p: Payload, key: string): Payload {
	const v = p[key];
	if (v === null || typeof v !== 'object' || Array.isArray(v)) return fail('bad_payload', key);
	return v as Payload;
}

export function optObject(p: Payload, key: string): Payload | null {
	if (p[key] === undefined || p[key] === null) return null;
	return reqObject(p, key);
}

export function reqStringArray(p: Payload, key: string, minLen: number, maxLen: number, itemMax = 128): string[] {
	const v = p[key];
	if (!Array.isArray(v) || v.length < minLen || v.length > maxLen) return fail('bad_payload', key);
	for (const s of v) if (typeof s !== 'string' || s.length === 0 || s.length > itemMax) fail('bad_payload', key);
	return v as string[];
}

export function reqEnum<T extends string>(p: Payload, key: string, values: readonly T[]): T {
	const v = p[key];
	if (typeof v !== 'string' || values.indexOf(v as T) < 0) return fail('bad_payload', key);
	return v as T;
}

const ID_RE = /^[A-Za-z0-9_\-:.]{1,80}$/;
const UUID_RE = /^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$/;

/** A content id (item, shop, job ...) or a character id. */
export function reqId(p: Payload, key: string): string {
	const v = reqString(p, key, 80);
	if (!ID_RE.test(v)) return fail('bad_payload', key);
	return v;
}

export function optId(p: Payload, key: string): string | null {
	if (p[key] === undefined || p[key] === null || p[key] === '') return null;
	return reqId(p, key);
}

export function reqUuid(p: Payload, key: string): string {
	const v = reqString(p, key, 36);
	if (!UUID_RE.test(v)) return fail('bad_payload', key);
	return v.toLowerCase();
}

export function isUuid(v: string): boolean {
	return UUID_RE.test(v);
}

/** Idempotency keys are client-made UUIDs (CONTRACTS section 4); a looser token is accepted for tools. */
export function reqIdempotencyKey(p: Payload): string {
	const v = p['idempotency_key'];
	if (typeof v !== 'string' || !/^[A-Za-z0-9\-_]{8,64}$/.test(v)) return fail('bad_idempotency_key');
	return v;
}
