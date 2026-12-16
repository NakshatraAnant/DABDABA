import { createHash, createHmac, randomBytes } from 'node:crypto';
import { describe, expect, it } from 'vitest';
import { base64UrlDecode, base64UrlEncode, hmacSha256, safeEqual, sha256Hex, toHex, utf8Bytes, utf8Decode } from '../../src/domain/crypto';
import { signSessionToken, verifySessionToken } from '../../src/domain/jwt';

describe('crypto agrees with OpenSSL', () => {
	it('SHA-256 at every padding boundary and for non-ASCII text', () => {
		for (const s of ['', 'a', 'x'.repeat(55), 'x'.repeat(56), 'x'.repeat(63), 'x'.repeat(64), 'x'.repeat(1000), 'नमस्ते 🙏'])
			expect(sha256Hex(s)).toBe(createHash('sha256').update(s, 'utf8').digest('hex'));
	});
	it('HMAC with short and long keys', () => {
		for (const k of ['k', 'k'.repeat(64), 'k'.repeat(200)])
			expect(toHex(hmacSha256(utf8Bytes(k), utf8Bytes('message')))).toBe(createHmac('sha256', k).update('message').digest('hex'));
	});
	it('base64url and UTF-8 round trips', () => {
		for (let n = 0; n < 20; n++) {
			const b = randomBytes(n);
			const e = base64UrlEncode(Array.from(b));
			expect(e).toBe(b.toString('base64url'));
			expect(base64UrlDecode(e)).toEqual(Array.from(b));
		}
		expect(utf8Decode(utf8Bytes('मुंबई 🛺'))).toBe('मुंबई 🛺');
		expect(safeEqual('abc', 'abd')).toBe(false);
		expect(safeEqual('abc', 'abc')).toBe(true);
	});
});

describe('session tokens', () => {
	const now = 1_800_000_000_000;
	const claims = { uid: '11111111-1111-4111-8111-111111111111', exp: now / 1000 + 60 } as any;
	const accepted = (token: string, key: string, at: number): boolean => {
		try {
			return !!verifySessionToken(token, key, at).claims;
		} catch {
			return false;
		}
	};
	it('accepts a good token only with the right key and before expiry', () => {
		const t = signSessionToken(claims, 'key');
		expect(accepted(t, 'key', now)).toBe(true);
		expect(accepted(t, 'other', now)).toBe(false);
		expect(accepted(t, 'key', now + 61_000)).toBe(false);
	});
	it('refuses alg none and a changed body', () => {
		const [, body, sig] = signSessionToken(claims, 'key').split('.');
		const none = base64UrlEncode(utf8Bytes('{"alg":"none","typ":"JWT"}'));
		expect(accepted(`${none}.${body}.`, 'key', now)).toBe(false);
		const head = base64UrlEncode(utf8Bytes('{"alg":"HS256","typ":"JWT"}'));
		const evil = base64UrlEncode(utf8Bytes(JSON.stringify({ ...claims, uid: '22222222-2222-4222-8222-222222222222' })));
		expect(accepted(`${head}.${evil}.${sig}`, 'key', now)).toBe(false);
	});
});
