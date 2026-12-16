// Verifies a Nakama session token (HS256 JWT signed with session.encryption_key) so the dedicated
// server can check a joining player's session through srv_session_validate.
import { base64UrlDecode, base64UrlEncode, hmacSha256, safeEqual, utf8Bytes, utf8Decode } from './crypto';

export interface SessionClaims {
	uid: string;
	usn: string;
	exp: number;
	tid?: string;
	vrs?: { [key: string]: string };
}

export type JwtProblem = 'malformed' | 'algorithm' | 'signature' | 'expired';

export function verifySessionToken(token: string, key: string, nowMs: number): { claims?: SessionClaims; problem?: JwtProblem } {
	const parts = token.split('.');
	if (parts.length !== 3 || !key) return { problem: 'malformed' };
	const headerBytes = base64UrlDecode(parts[0]);
	const payloadBytes = base64UrlDecode(parts[1]);
	if (!headerBytes || !payloadBytes) return { problem: 'malformed' };
	let header: { alg?: string };
	let claims: SessionClaims;
	try {
		header = JSON.parse(utf8Decode(headerBytes));
		claims = JSON.parse(utf8Decode(payloadBytes));
	} catch (_e) {
		return { problem: 'malformed' };
	}
	if (header.alg !== 'HS256') return { problem: 'algorithm' };
	const expected = base64UrlEncode(hmacSha256(utf8Bytes(key), utf8Bytes(`${parts[0]}.${parts[1]}`)));
	if (!safeEqual(expected, parts[2].replace(/=+$/, ''))) return { problem: 'signature' };
	if (typeof claims.uid !== 'string' || typeof claims.exp !== 'number') return { problem: 'malformed' };
	if (claims.exp * 1000 <= nowMs) return { problem: 'expired' };
	return { claims };
}

/** Builds a token the way Nakama does; used by the tests and the local tools. */
export function signSessionToken(claims: SessionClaims, key: string): string {
	const enc = (o: unknown): string => base64UrlEncode(utf8Bytes(JSON.stringify(o)));
	const head = enc({ alg: 'HS256', typ: 'JWT' });
	const body = enc(claims);
	return `${head}.${body}.${base64UrlEncode(hmacSha256(utf8Bytes(key), utf8Bytes(`${head}.${body}`)))}`;
}
