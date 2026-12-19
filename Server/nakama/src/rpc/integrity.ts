// Play Integrity (docs/02 anti-cheat table, "Modified apps"): the phone gets a one-time nonce, asks
// Google Play for a token bound to it, and Nakama has Google decode that token. The verdict never locks
// anybody out by itself: it is logged and shown to moderators beside reports (D-422).
import { Call, clientRpc } from '../handler';
import { one, str, num } from '../db';
import { fail } from '../errors';
import { Payload, reqEnum, reqString } from '../validate';
import { requireProfile } from '../repo';
import { closeForAge } from './account';

const NONCE_VALID_MS = 10 * 60 * 1000;
const TOKEN_URL = 'https://oauth2.googleapis.com/token';

function nonce(call: Call): { [k: string]: unknown } {
	requireProfile(call.db, call.userId);
	// Two random uuids: 64 characters that are valid in base64url, as Play requires.
	const value = (call.nk.uuidv4() + call.nk.uuidv4()).replace(/-/g, '');
	call.db.exec(
		`INSERT INTO integrity_checks (user_id, nonce, nonce_ms) VALUES ($1, $2, $3)
		 ON CONFLICT (user_id) DO UPDATE SET nonce = EXCLUDED.nonce, nonce_ms = EXCLUDED.nonce_ms`,
		[call.userId, value, call.now],
	);
	return { nonce: value };
}

/** Null when Google could not be asked, which says nothing about the player. */
function decodeToken(call: Call, token: string, packageName: string): { [k: string]: any } | null {
	const iat = Math.floor(call.now / 1000);
	const assertion = call.nk.jwtGenerate('RS256', call.env['GOOGLE_IAP_PRIVATE_KEY'].replace(/\\n/g, '\n'), {
		iss: call.env['GOOGLE_IAP_CLIENT_EMAIL'],
		scope: 'https://www.googleapis.com/auth/playintegrity',
		aud: TOKEN_URL,
		iat,
		exp: iat + 600,
	});
	const auth = call.nk.httpRequest(TOKEN_URL, 'post', { 'Content-Type': 'application/x-www-form-urlencoded' }, `grant_type=${encodeURIComponent('urn:ietf:params:oauth:grant-type:jwt-bearer')}&assertion=${assertion}`, 5000);
	if (auth.code !== 200) {
		call.log.warn('integrity_auth_failed', { code: auth.code });
		return null;
	}
	const res = call.nk.httpRequest(
		`https://playintegrity.googleapis.com/v1/${packageName}:decodeIntegrityToken`,
		'post',
		{ 'Content-Type': 'application/json', Authorization: `Bearer ${JSON.parse(auth.body).access_token}` },
		JSON.stringify({ integrity_token: token }),
		5000,
	);
	// 400 means the token itself is bad; anything else is Google's or our configuration problem.
	if (res.code === 400) return {};
	if (res.code !== 200) {
		call.log.warn('integrity_decode_failed', { code: res.code });
		return null;
	}
	return JSON.parse(res.body).tokenPayloadExternal || {};
}

/**
 * The phone adds one of these to the nonce before it asks Play for the token, so Google signs the age answer
 * together with the proof that the app and phone are genuine. Changing the answer afterwards breaks the nonce (D-808).
 */
export const AGE_CODES = { unknown: '_unk', adult: '_a18', under_18: '_u18' } as const;

export function judge(p: { [k: string]: any }, expectedNonce: string, packageName: string): string[] {
	const problems: string[] = [];
	const request = p.requestDetails || {};
	if (request.nonce !== expectedNonce) problems.push('nonce');
	if (request.requestPackageName !== packageName) problems.push('package');
	if ((p.appIntegrity || {}).appRecognitionVerdict !== 'PLAY_RECOGNIZED') problems.push('app');
	const device = (p.deviceIntegrity || {}).deviceRecognitionVerdict;
	if (!Array.isArray(device) || device.indexOf('MEETS_DEVICE_INTEGRITY') < 0) problems.push('device');
	return problems;
}

function submit(call: Call, req: Payload): { [k: string]: unknown } {
	const token = reqString(req, 'token', 16 * 1024);
	const age = reqEnum(req, 'age_status', ['unknown', 'adult', 'under_18'] as const);
	requireProfile(call.db, call.userId);
	// Closing needs no proof: lying about it only harms the liar.
	if (age === 'under_18') closeForAge(call.db, call.userId, call.now);
	const packageName = call.env['GOOGLE_PLAY_PACKAGE_NAME'] || '';
	const row = one(call.db, "SELECT nonce, nonce_ms FROM integrity_checks WHERE user_id = $1 AND nonce <> ''", [call.userId]);
	if (!row || num(row, 'nonce_ms') + NONCE_VALID_MS < call.now) return fail('nonce_expired');
	// Spent before Google is asked, so one token is never checked twice.
	call.db.exec("UPDATE integrity_checks SET nonce = '' WHERE user_id = $1", [call.userId]);
	if (!packageName || !call.env['GOOGLE_IAP_CLIENT_EMAIL'] || !call.env['GOOGLE_IAP_PRIVATE_KEY']) return { checked: false };
	let decoded: { [k: string]: any } | null = null;
	try {
		decoded = decodeToken(call, token, packageName);
	} catch (e) {
		call.log.warn('integrity_unavailable', { detail: e instanceof Error ? e.message : String(e) });
	}
	if (!decoded) return { checked: false };
	const problems = judge(decoded, str(row, 'nonce') + AGE_CODES[age], packageName);
	call.db.exec('UPDATE integrity_checks SET verdict = $2, detail = $3, checked_ms = $4 WHERE user_id = $1', [call.userId, problems.length ? 'suspicious' : 'genuine', problems.join(','), call.now]);
	if (problems.length) call.log.warn('integrity_suspicious', { problems: problems.join(',') });
	if (!problems.length && age === 'adult') {
		const n = call.db.exec('UPDATE account_profiles SET verified_adult = true, updated_ms = $2 WHERE user_id = $1 AND NOT verified_adult AND NOT age_blocked', [call.userId, call.now]);
		if (n > 0) call.log.info('adult_verified', { by: 'play' });
	}
	// The phone is not told the verdict, so a modified app learns nothing from it.
	return { checked: true };
}

export function rpcIntegrityNonce(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('integrity_nonce', ctx, logger, nk, payload, nonce);
}
export function rpcIntegritySubmit(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('integrity_submit', ctx, logger, nk, payload, submit);
}
