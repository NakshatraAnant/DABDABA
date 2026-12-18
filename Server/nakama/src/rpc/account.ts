// Accounts: age gate and DPDP consent, profile, daily play-time limits with a parental PIN
// (2026 Online Gaming Rules), data export and deletion (DPDP Act), verified-adult flag (D-035).
import { Call, clientRpc, serverRpc } from '../handler';
import { Db, json, num, one, str } from '../db';
import { fail } from '../errors';
import { Payload, optString, reqBool, reqInt, reqObject, reqString, reqUuid, reqEnum } from '../validate';
import { getProfile, listCharacters, profileView, requireProfile, isNewPlayer, playtimeToday } from '../repo';
import { isAdult, meetsMinimumAge } from '../domain/age';
import { istDay, istYear, DAY_MS } from '../domain/time';
import { sha256Hex, safeEqual } from '../domain/crypto';

const CONSENT_KEYS = ['analytics', 'crash_reports', 'personalised_ads'];
const PIN_RE = /^[0-9]{4,6}$/;
const PIN_MAX_FAILURES = 5;
const PIN_LOCK_MS = 15 * 60 * 1000;
/** Grace period before an account deletion runs, so a mistaken request can be cancelled. */
export const DELETION_GRACE_MS = 7 * DAY_MS;
/** Longest accepted heartbeat; the dedicated server sends one every minute. */
const MAX_HEARTBEAT_S = 300;

function readConsents(req: Payload, adult: boolean): { [k: string]: boolean } {
	const raw = reqObject(req, 'consents');
	const out: { [k: string]: boolean } = {};
	for (const k of CONSENT_KEYS) out[k] = raw[k] === true;
	// No tracking and no personalised advertising for players who may be minors (DPDP Act s.9).
	if (!adult) {
		out.analytics = false;
		out.personalised_ads = false;
	}
	return out;
}

function bootstrap(call: Call, req: Payload): { [k: string]: unknown } {
	const year = istYear(call.now);
	const birthYear = reqInt(req, 'birth_year', 1900, year);
	const consentVersion = reqString(req, 'consent_version', 32);
	// Under-age sign-ups are refused before anything about them is stored.
	if (!meetsMinimumAge(birthYear, year)) fail('below_minimum_age');
	const consents = readConsents(req, isAdult(birthYear, year));
	const existing = getProfile(call.db, call.userId);
	if (existing && existing.birth_year !== birthYear) fail('birth_year_locked');
	if (!existing) {
		call.db.exec(
			`INSERT INTO account_profiles (user_id, birth_year, consent_version, consents, created_ms, updated_ms)
			 VALUES ($1, $2, $3, $4::jsonb, $5, $5) ON CONFLICT (user_id) DO NOTHING`,
			[call.userId, birthYear, consentVersion, JSON.stringify(consents), call.now],
		);
	} else {
		call.db.exec('UPDATE account_profiles SET consent_version = $2, consents = $3::jsonb, updated_ms = $4 WHERE user_id = $1', [
			call.userId,
			consentVersion,
			JSON.stringify(consents),
			call.now,
		]);
	}
	if (!existing || existing.consent_version !== consentVersion || JSON.stringify(existing.consents) !== JSON.stringify(consents)) {
		call.db.exec('INSERT INTO consent_log (user_id, consent_version, consents, created_ms) VALUES ($1, $2, $3::jsonb, $4)', [
			call.userId,
			consentVersion,
			JSON.stringify(consents),
			call.now,
		]);
	}
	call.log.info('account_bootstrap', { new_account: !existing, consent_version: consentVersion });
	return { profile: profileView(call.db, requireProfile(call.db, call.userId), call.now) };
}

function getProfileRpc(call: Call): { [k: string]: unknown } {
	return { profile: profileView(call.db, requireProfile(call.db, call.userId), call.now) };
}

export function hashPin(pin: string, salt: string): string {
	return sha256Hex(`${salt}:${pin}`);
}

function setLimits(call: Call, req: Payload): { [k: string]: unknown } {
	const p = requireProfile(call.db, call.userId);
	const minutes = reqInt(req, 'daily_limit_minutes', 0, 1440);
	const pin = optString(req, 'parental_pin', 6);
	const newPin = optString(req, 'new_parental_pin', 6);
	if (pin !== null && !PIN_RE.test(pin)) fail('bad_payload', 'parental_pin');
	if (newPin !== null && !PIN_RE.test(newPin)) fail('bad_payload', 'new_parental_pin');

	let salt = p.parental_pin_salt;
	let hash = p.parental_pin_hash;
	if (p.has_pin) {
		if (p.pin_locked_until_ms > call.now) fail('pin_locked');
		if (pin === null) fail('pin_required');
		if (!safeEqual(hashPin(pin, p.parental_pin_salt), p.parental_pin_hash)) {
			const failures = p.pin_failures + 1;
			const lockUntil = failures >= PIN_MAX_FAILURES ? call.now + PIN_LOCK_MS : 0;
			call.db.exec('UPDATE account_profiles SET pin_failures = $2, pin_locked_until_ms = $3 WHERE user_id = $1', [
				call.userId,
				failures >= PIN_MAX_FAILURES ? 0 : failures,
				lockUntil,
			]);
			call.log.warn('parental_pin_wrong', { failures });
			fail(lockUntil > 0 ? 'pin_locked' : 'pin_wrong');
		}
		if (newPin !== null) {
			salt = call.nk.uuidv4();
			hash = hashPin(newPin, salt);
		}
	} else {
		// No PIN yet: whoever sets limits may set one (parent at the child's phone).
		const first = newPin !== null ? newPin : pin;
		if (first !== null) {
			salt = call.nk.uuidv4();
			hash = hashPin(first, salt);
		}
	}
	call.db.exec(
		`UPDATE account_profiles SET daily_limit_s = $2, parental_pin_hash = nullif($3, ''), parental_pin_salt = nullif($4, ''),
			pin_failures = 0, pin_locked_until_ms = 0, updated_ms = $5 WHERE user_id = $1`,
		[call.userId, minutes * 60, hash, salt, call.now],
	);
	return { profile: profileView(call.db, requireProfile(call.db, call.userId), call.now) };
}

/** Everything personal the backend holds about the caller (DPDP right of access). */
export function collectExport(db: Db, userId: string): { [k: string]: unknown } {
	const characters = listCharacters(db, userId);
	const ids = characters.map((c) => c.id);
	const q = (sql: string, params: unknown[]): { [k: string]: unknown }[] =>
		db.query(sql, params).map((r) => {
			const o: { [k: string]: unknown } = {};
			for (const k of Object.keys(r)) {
				const v = r[k];
				o[k] = typeof v === 'string' && (k.endsWith('_json') || k === 'consents' || k === 'appearance' || k === 'state' || k === 'value' || k === 'charges' || k === 'granted' || k === 'location')
					? json(r, k, v)
					: v;
			}
			return o;
		});
	const p = getProfile(db, userId);
	const owners = JSON.stringify(ids);
	return {
		user_id: userId,
		profile: p
			? {
					birth_year: p.birth_year,
					verified_adult: p.verified_adult,
					daily_limit_s: p.daily_limit_s,
					parental_pin_set: p.has_pin,
					total_playtime_s: p.total_playtime_s,
					strikes: p.strikes,
					created_ms: p.created_ms,
				}
			: null,
		consent_history: q('SELECT consent_version, consents::text AS consents, created_ms FROM consent_log WHERE user_id = $1 ORDER BY id', [userId]),
		playtime: q('SELECT day, seconds FROM playtime_daily WHERE user_id = $1 ORDER BY day', [userId]),
		characters: q(
			'SELECT id, slot, server_id, name, level, xp, street_rep, civic_rep, appearance::text AS appearance, state::text AS state, created_ms FROM characters WHERE user_id = $1 AND deleted_ms IS NULL ORDER BY slot',
			[userId],
		),
		ledger: q(
			`SELECT owner_kind, owner_id, currency, delta, balance_after, reason, created_ms FROM ledger_entries
			 WHERE (owner_kind = 'character' AND owner_id IN (SELECT jsonb_array_elements_text($1::jsonb))) OR (owner_kind = 'account' AND owner_id = $2) ORDER BY id`,
			[owners, userId],
		),
		inventory: q('SELECT character_id, item_id, quantity FROM inventory WHERE character_id IN (SELECT jsonb_array_elements_text($1::jsonb)) AND quantity > 0', [owners]),
		vehicles: q('SELECT id, character_id, vehicle_row, plate, insurance_until_ms, puc_until_ms, condition::text AS condition FROM owned_vehicles WHERE character_id IN (SELECT jsonb_array_elements_text($1::jsonb))', [owners]),
		documents: q('SELECT character_id, doc, issued_ms, expires_ms FROM character_documents WHERE character_id IN (SELECT jsonb_array_elements_text($1::jsonb))', [owners]),
		licences: q('SELECT character_id, licence_class, kind, issued_ms FROM licences WHERE character_id IN (SELECT jsonb_array_elements_text($1::jsonb))', [owners]),
		licence_passes: q('SELECT character_id, licence_class, kind, passed_ms FROM licence_passes WHERE character_id IN (SELECT jsonb_array_elements_text($1::jsonb))', [owners]),
		challans: q('SELECT id, character_id, offence_id, amount, issued_ms, paid_ms, location::text AS location FROM challans WHERE character_id IN (SELECT jsonb_array_elements_text($1::jsonb))', [owners]),
		criminal_records: q('SELECT id, character_id, charges::text AS charges, fir_level, status, created_ms FROM criminal_records WHERE character_id IN (SELECT jsonb_array_elements_text($1::jsonb))', [owners]),
		property: q('SELECT server_id, flat_id, character_id, price, bought_ms FROM property_ownership WHERE character_id IN (SELECT jsonb_array_elements_text($1::jsonb))', [owners]),
		tenancies: q('SELECT server_id, room_id, character_id, paid_until_ms FROM tenancies WHERE character_id IN (SELECT jsonb_array_elements_text($1::jsonb))', [owners]),
		factions: q('SELECT character_id, faction_id, server_id, rank, joined_ms FROM faction_members WHERE character_id IN (SELECT jsonb_array_elements_text($1::jsonb))', [owners]),
		purchases: q('SELECT id, sku, status, granted::text AS granted, created_ms, refunded_ms FROM purchases WHERE user_id = $1', [userId]),
		cosmetics: q('SELECT cosmetic_id, source, revoked, created_ms FROM cosmetics_owned WHERE user_id = $1', [userId]),
		season_pass: q('SELECT season, premium, xp FROM season_pass WHERE user_id = $1', [userId]),
		ad_claims: q('SELECT reward_id, ad_unit, impression_id, day, value::text AS value, created_ms FROM ad_claims WHERE user_id = $1', [userId]),
		reports_filed: q('SELECT id, target_user_id, reason, details, status, created_ms FROM reports WHERE reporter_user_id = $1', [userId]),
		moderation_actions: q('SELECT action, reason, duration_s, created_ms FROM moderation_actions WHERE target_user_id = $1', [userId]),
		integrity: q('SELECT verdict, detail, checked_ms FROM integrity_checks WHERE user_id = $1', [userId]),
		blocks: q('SELECT target_user_id, created_ms FROM blocks WHERE user_id = $1', [userId]),
		history: q('SELECT mission_id, best_score, completed_ms FROM history_completions WHERE user_id = $1', [userId]),
		data_requests: q('SELECT kind, status, requested_ms, scheduled_ms, completed_ms FROM data_requests WHERE user_id = $1', [userId]),
	};
}

function exportData(call: Call): { [k: string]: unknown } {
	call.db.exec("INSERT INTO data_requests (id, user_id, kind, status, requested_ms, completed_ms) VALUES ($1, $2, 'export', 'done', $3, $3)", [
		call.nk.uuidv4(),
		call.userId,
		call.now,
	]);
	return { export: collectExport(call.db, call.userId) };
}

function deleteRequest(call: Call, req: Payload): { [k: string]: unknown } {
	if (reqBool(req, 'confirm') !== true) fail('confirm_required');
	const existing = one(call.db, "SELECT scheduled_ms FROM data_requests WHERE user_id = $1 AND kind = 'delete' AND status = 'scheduled'", [call.userId]);
	if (existing) return { scheduled_for: num(existing, 'scheduled_ms') };
	const when = call.now + DELETION_GRACE_MS;
	call.db.exec("INSERT INTO data_requests (id, user_id, kind, status, requested_ms, scheduled_ms) VALUES ($1, $2, 'delete', 'scheduled', $3, $4)", [
		call.nk.uuidv4(),
		call.userId,
		call.now,
		when,
	]);
	call.db.exec('UPDATE account_profiles SET deletion_scheduled_ms = $2 WHERE user_id = $1', [call.userId, when]);
	call.log.info('deletion_scheduled', { scheduled_for: when });
	return { scheduled_for: when };
}

function deleteCancel(call: Call): { [k: string]: unknown } {
	const n = call.db.exec("UPDATE data_requests SET status = 'cancelled', completed_ms = $2 WHERE user_id = $1 AND kind = 'delete' AND status = 'scheduled'", [
		call.userId,
		call.now,
	]);
	call.db.exec('UPDATE account_profiles SET deletion_scheduled_ms = NULL WHERE user_id = $1', [call.userId]);
	return { cancelled: n > 0 };
}

/**
 * Erases a user's personal data. Financial records (ledger, purchases) and safety records
 * (reports, moderation actions) are kept, keyed only by the now-meaningless account id, because
 * tax law and the 2026 Rules' retention duty require them; names, appearance, birth year,
 * consents, play time and social data are removed and the Nakama account is deleted.
 */
export function eraseUser(db: Db, nk: nkruntime.Nakama, userId: string, now: number): void {
	for (const c of listCharacters(db, userId)) {
		db.exec(
			`UPDATE characters SET deleted_ms = $2, name = 'deleted', name_key = 'deleted-' || id, appearance = '{}'::jsonb, state = '{}'::jsonb WHERE id = $1`,
			[c.id, now],
		);
		db.exec('DELETE FROM licence_passes WHERE character_id = $1', [c.id]);
	}
	db.exec('DELETE FROM consent_log WHERE user_id = $1', [userId]);
	db.exec('DELETE FROM playtime_daily WHERE user_id = $1', [userId]);
	db.exec('DELETE FROM blocks WHERE user_id = $1 OR target_user_id = $1', [userId]);
	db.exec('DELETE FROM history_badges WHERE user_id = $1', [userId]);
	db.exec('DELETE FROM guide_licences WHERE user_id = $1', [userId]);
	db.exec('DELETE FROM history_completions WHERE user_id = $1', [userId]);
	db.exec('DELETE FROM cosmetics_owned WHERE user_id = $1', [userId]);
	db.exec("UPDATE reports SET details = '', chat_excerpt = '', chat_log = NULL WHERE reporter_user_id = $1", [userId]);
	db.exec('DELETE FROM integrity_checks WHERE user_id = $1', [userId]);
	db.exec('DELETE FROM moderation_events WHERE user_id = $1', [userId]);
	db.exec('DELETE FROM account_profiles WHERE user_id = $1', [userId]);
	db.exec("UPDATE data_requests SET status = 'completed', completed_ms = $2 WHERE user_id = $1 AND kind = 'delete' AND status = 'scheduled'", [userId, now]);
	try {
		nk.accountDeleteId(userId, false);
	} catch (_e) {
		// The Nakama account may already be gone (deleted from the console); the data above is what matters.
	}
}


/** Deletes data that has reached the age promised in legal/DATA_INVENTORY.md. Open reports are kept until a moderator closes them. */
export function purgeExpired(db: Db, now: number): { [k: string]: number } {
	const before = (days: number) => now - days * DAY_MS;
	const out: { [k: string]: number } = {};
	// Nakama's own table; chat that matters to a report is copied into the report.
	if (one(db, "SELECT 1 AS t WHERE to_regclass('message') IS NOT NULL", [])) {
		out.chat = db.exec('DELETE FROM message WHERE create_time < to_timestamp($1::float8 / 1000)', [before(30)]);
	}
	out.playtime = db.exec('DELETE FROM playtime_daily WHERE day < $1', [istDay(before(90))]);
	// The game servers delete the clip files themselves after the same 30 days.
	out.clips = db.exec("UPDATE reports SET clip_id = NULL, clip_uri = NULL, chat_log = NULL WHERE created_ms < $1 AND status <> 'open' AND (clip_id IS NOT NULL OR clip_uri IS NOT NULL OR chat_log IS NOT NULL)", [before(30)]);
	out.reports = db.exec("DELETE FROM reports WHERE created_ms < $1 AND status <> 'open'", [before(365)]);
	out.moderation = db.exec('DELETE FROM moderation_actions a WHERE a.created_ms < $1 AND NOT EXISTS (SELECT 1 FROM account_profiles p WHERE p.user_id = a.target_user_id)', [before(365)]);
	out.data_requests = db.exec("DELETE FROM data_requests WHERE completed_ms < $1 AND status <> 'scheduled'", [before(365)]);
	out.integrity = db.exec('DELETE FROM integrity_checks WHERE greatest(nonce_ms, coalesce(checked_ms, 0)) < $1', [before(30)]);
	out.moderation_events = db.exec('DELETE FROM moderation_events WHERE created_ms < $1', [before(30)]);
	return out;
}

function processDeletions(call: Call, req: Payload): { [k: string]: unknown } {
	const limit = typeof req['limit'] === 'number' ? Math.min(500, Math.max(1, Math.floor(req['limit'] as number))) : 100;
	const due = call.db.query(
		"SELECT DISTINCT user_id FROM data_requests WHERE kind = 'delete' AND status = 'scheduled' AND scheduled_ms <= $1 LIMIT $2",
		[call.now, limit],
	);
	const done: string[] = [];
	for (const r of due) {
		const uid = str(r, 'user_id');
		eraseUser(call.db, call.nk, uid, call.now);
		done.push(uid);
	}
	call.log.info('deletions_processed', { count: done.length });
	const purged = purgeExpired(call.db, call.now);
	call.log.info('expired_data_purged', purged);
	return { erased: done.length, purged };
}

function heartbeat(call: Call, req: Payload): { [k: string]: unknown } {
	const userId = reqUuid(req, 'user_id');
	const seconds = reqInt(req, 'seconds', 1, MAX_HEARTBEAT_S);
	const day = istDay(call.now);
	call.db.exec(
		`INSERT INTO playtime_daily (user_id, day, seconds) VALUES ($1, $2, $3)
		 ON CONFLICT (user_id, day) DO UPDATE SET seconds = playtime_daily.seconds + EXCLUDED.seconds`,
		[userId, day, seconds],
	);
	call.db.exec('UPDATE account_profiles SET total_playtime_s = total_playtime_s + $2 WHERE user_id = $1', [userId, seconds]);
	const p = getProfile(call.db, userId);
	const today = playtimeToday(call.db, userId, call.now);
	const limit = p ? p.daily_limit_s : 0;
	return {
		playtime_today_s: today,
		daily_limit_s: limit,
		limit_reached: limit > 0 && today >= limit,
		remaining_s: limit > 0 ? Math.max(0, limit - today) : null,
		new_player: isNewPlayer(p),
	};
}

const AGE_STATUSES = ['unknown', 'verified_adult', 'verified_minor', 'supervised'] as const;

/**
 * The phone's report of Google Play's age signal. A modified client can send anything, so a report
 * may only take adult features away. It never turns verified_adult on: that needs proof the backend
 * can check itself (srv_set_verified_adult). The ages in the payload are neither stored nor logged.
 */
function ageSignal(call: Call, req: Payload): { [k: string]: unknown } {
	const status = reqEnum(req, 'status', AGE_STATUSES);
	requireProfile(call.db, call.userId);
	if (status === 'verified_minor' || status === 'supervised') {
		call.db.exec('UPDATE account_profiles SET verified_adult = false, updated_ms = $2 WHERE user_id = $1 AND verified_adult', [call.userId, call.now]);
	}
	return { profile: profileView(call.db, requireProfile(call.db, call.userId), call.now) };
}

function setVerifiedAdult(call: Call, req: Payload): { [k: string]: unknown } {
	const userId = reqUuid(req, 'user_id');
	const verified = reqBool(req, 'verified');
	const n = call.db.exec('UPDATE account_profiles SET verified_adult = $2, updated_ms = $3 WHERE user_id = $1', [userId, verified, call.now]);
	if (n === 0) fail('profile_missing');
	call.log.info('verified_adult_set', { target: userId, verified });
	const p = requireProfile(call.db, userId);
	return { profile: profileView(call.db, p, call.now) };
}

export function rpcAccountBootstrap(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('account_bootstrap', ctx, logger, nk, payload, bootstrap);
}
export function rpcAccountGetProfile(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('account_get_profile', ctx, logger, nk, payload, getProfileRpc, { allowBanned: true });
}
export function rpcAccountSetLimits(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('account_set_limits', ctx, logger, nk, payload, setLimits);
}
export function rpcAccountExportData(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('account_export_data', ctx, logger, nk, payload, exportData, { allowBanned: true });
}
export function rpcAccountDeleteRequest(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('account_delete_request', ctx, logger, nk, payload, deleteRequest, { allowBanned: true });
}
export function rpcAccountDeleteCancel(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('account_delete_cancel', ctx, logger, nk, payload, deleteCancel, { allowBanned: true });
}
export function rpcSrvPlaytimeHeartbeat(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_playtime_heartbeat', ctx, logger, nk, payload, heartbeat);
}
export function rpcSrvSetVerifiedAdult(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_set_verified_adult', ctx, logger, nk, payload, setVerifiedAdult);
}
export function rpcSrvProcessDeletions(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return serverRpc('srv_process_deletions', ctx, logger, nk, payload, processDeletions);
}


export function rpcAccountAgeSignal(ctx: nkruntime.Context, logger: nkruntime.Logger, nk: nkruntime.Nakama, payload: string): string {
	return clientRpc('account_age_signal', ctx, logger, nk, payload, ageSignal);
}
