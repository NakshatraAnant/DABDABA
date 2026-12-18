// Shared reads used by many RPCs: characters, profiles, licences, documents, factions and the
// derived flags (new-player protection, bans, mutes). Writes live with the RPC that owns them.
import { Db, Row, bool, json, num, numOrNull, one, str } from './db';
import { fail } from './errors';
import { C } from './domain/content';
import { ageBounds, isAdult, voiceEligible } from './domain/age';
import { istDay, istYear } from './domain/time';

export interface Character {
	id: string;
	user_id: string;
	slot: number;
	server_id: string;
	name: string;
	level: number;
	xp: number;
	street_rep: number;
	civic_rep: number;
	appearance: { [key: string]: unknown };
	/** What the city server saved last; empty for a character that has never been in the city. */
	state: { [key: string]: unknown };
	created_ms: number;
}

const CHAR_COLS = 'id, user_id, slot, server_id, name, level, xp, street_rep, civic_rep, appearance::text AS appearance, state::text AS state, created_ms';

export function toCharacter(r: Row): Character {
	return {
		id: str(r, 'id'),
		user_id: str(r, 'user_id'),
		slot: num(r, 'slot'),
		server_id: str(r, 'server_id'),
		name: str(r, 'name'),
		level: num(r, 'level'),
		xp: num(r, 'xp'),
		street_rep: num(r, 'street_rep'),
		civic_rep: num(r, 'civic_rep'),
		appearance: json(r, 'appearance', {}),
		state: json(r, 'state', {}),
		created_ms: num(r, 'created_ms'),
	};
}

export function getCharacter(db: Db, id: string): Character | null {
	const r = one(db, `SELECT ${CHAR_COLS} FROM characters WHERE id = $1 AND deleted_ms IS NULL`, [id]);
	return r ? toCharacter(r) : null;
}

/** Ids of everything a character may wear: clothes and gear bought in shops, and the account's cosmetics. */
export function wardrobeOf(db: Db, c: Character): string[] {
	const wearable = C.prices.items.filter((p) => p.category === 'clothing' || p.category === 'gear').map((p) => p.id as string);
	const bought = db
		.query('SELECT item_id FROM inventory WHERE character_id = $1 AND quantity > 0 ORDER BY item_id', [c.id])
		.map((r) => str(r, 'item_id'))
		.filter((id) => wearable.indexOf(id) >= 0);
	const cosmetics = db
		.query('SELECT cosmetic_id FROM cosmetics_owned WHERE user_id = $1 AND NOT revoked ORDER BY cosmetic_id', [c.user_id])
		.map((r) => str(r, 'cosmetic_id'));
	return bought.concat(cosmetics);
}

export function requireCharacter(db: Db, id: string): Character {
	return getCharacter(db, id) || fail('character_not_found', id);
}

/** A character the calling user owns; anything else reads as not found. */
export function requireOwnCharacter(db: Db, userId: string, id: string): Character {
	const c = getCharacter(db, id);
	if (!c || c.user_id !== userId) return fail('character_not_found', id);
	return c;
}

export function listCharacters(db: Db, userId: string): Character[] {
	return db.query(`SELECT ${CHAR_COLS} FROM characters WHERE user_id = $1 AND deleted_ms IS NULL ORDER BY slot`, [userId]).map(toCharacter);
}

export interface Profile {
	user_id: string;
	birth_year: number;
	consent_version: string;
	consents: { [key: string]: boolean };
	verified_adult: boolean;
	daily_limit_s: number;
	has_pin: boolean;
	pin_failures: number;
	pin_locked_until_ms: number;
	parental_pin_hash: string;
	parental_pin_salt: string;
	total_playtime_s: number;
	gold_debt: number;
	chat_muted_until_ms: number;
	shadow_muted: boolean;
	strikes: number;
	deletion_scheduled_ms: number | null;
	created_ms: number;
}

export function getProfile(db: Db, userId: string): Profile | null {
	const r = one(
		db,
		`SELECT user_id, birth_year, consent_version, consents::text AS consents, verified_adult, daily_limit_s,
			coalesce(parental_pin_hash, '') AS parental_pin_hash, coalesce(parental_pin_salt, '') AS parental_pin_salt,
			pin_failures, pin_locked_until_ms, total_playtime_s, gold_debt, chat_muted_until_ms, shadow_muted, strikes,
			deletion_scheduled_ms, created_ms
		 FROM account_profiles WHERE user_id = $1`,
		[userId],
	);
	if (!r) return null;
	return {
		user_id: str(r, 'user_id'),
		birth_year: num(r, 'birth_year'),
		consent_version: str(r, 'consent_version'),
		consents: json(r, 'consents', {}),
		verified_adult: bool(r, 'verified_adult'),
		daily_limit_s: num(r, 'daily_limit_s'),
		has_pin: str(r, 'parental_pin_hash') !== '',
		pin_failures: num(r, 'pin_failures'),
		pin_locked_until_ms: num(r, 'pin_locked_until_ms'),
		parental_pin_hash: str(r, 'parental_pin_hash'),
		parental_pin_salt: str(r, 'parental_pin_salt'),
		total_playtime_s: num(r, 'total_playtime_s'),
		gold_debt: num(r, 'gold_debt'),
		chat_muted_until_ms: num(r, 'chat_muted_until_ms'),
		shadow_muted: bool(r, 'shadow_muted'),
		strikes: num(r, 'strikes'),
		deletion_scheduled_ms: numOrNull(r, 'deletion_scheduled_ms'),
		created_ms: num(r, 'created_ms'),
	};
}

export function requireProfile(db: Db, userId: string): Profile {
	return getProfile(db, userId) || fail('profile_missing');
}

export function playtimeToday(db: Db, userId: string, now: number): number {
	return num(one(db, 'SELECT seconds FROM playtime_daily WHERE user_id = $1 AND day = $2', [userId, istDay(now)]), 'seconds');
}

export function protectionSeconds(): number {
	return C.economy.new_player_protection.playtime_minutes * 60;
}

/** New-player protection lasts for the first 3 hours of play on the account (economy.json). */
export function isNewPlayer(p: Profile | null): boolean {
	return !p || p.total_playtime_s < protectionSeconds();
}

/** Contract profile view (CONTRACTS section 4, account_get_profile). */
export function profileView(db: Db, p: Profile, now: number): { [key: string]: unknown } {
	const year = istYear(now);
	const remaining = protectionSeconds() - p.total_playtime_s;
	return {
		user_id: p.user_id,
		birth_year: p.birth_year,
		age_range: ageBounds(p.birth_year, year),
		is_adult: isAdult(p.birth_year, year),
		verified_adult: p.verified_adult,
		voice_eligible: voiceEligible(p.birth_year, year, p.verified_adult),
		// Protection is measured in play time; this is when it ends if the player keeps playing now.
		new_player_until: remaining > 0 ? now + remaining * 1000 : null,
		new_player_remaining_s: Math.max(0, remaining),
		consent_version: p.consent_version,
		consents: p.consents,
		playtime_today_s: playtimeToday(db, p.user_id, now),
		daily_limit_s: p.daily_limit_s,
		parental_pin_set: p.has_pin,
		total_playtime_s: p.total_playtime_s,
		chat_muted_until: p.chat_muted_until_ms > now ? p.chat_muted_until_ms : null,
		deletion_scheduled_for: p.deletion_scheduled_ms,
	};
}

export interface LicenceState {
	status: 'valid' | 'suspended' | 'renewal_required';
	serious_count: number;
	suspended_until: number | null;
	classes: { licence_class: string; kind: 'learner' | 'full'; issued_ms: number }[];
}

export function licenceState(db: Db, characterId: string, now: number): LicenceState {
	const s = one(db, 'SELECT serious_count, suspended_until_ms, renewal_required FROM licence_status WHERE character_id = $1', [characterId]);
	const until = num(s, 'suspended_until_ms');
	const classes = db
		.query('SELECT licence_class, kind, issued_ms FROM licences WHERE character_id = $1 ORDER BY licence_class', [characterId])
		.map((r) => ({ licence_class: str(r, 'licence_class'), kind: str(r, 'kind') as 'learner' | 'full', issued_ms: num(r, 'issued_ms') }));
	let status: LicenceState['status'] = 'valid';
	if (until > now) status = 'suspended';
	else if (bool(s, 'renewal_required')) status = 'renewal_required';
	return { status, serious_count: num(s, 'serious_count'), suspended_until: until > now ? until : null, classes };
}

/** Holds a usable licence of `cls` (a full one unless learners are allowed). */
export function hasLicence(state: LicenceState, cls: string, allowLearner: boolean): boolean {
	if (state.status !== 'valid') return false;
	return state.classes.some((c) => c.licence_class === cls && (allowLearner || c.kind === 'full'));
}

export function documentValid(db: Db, characterId: string, doc: string, now: number): boolean {
	const r = one(db, 'SELECT expires_ms FROM character_documents WHERE character_id = $1 AND doc = $2', [characterId, doc]);
	if (!r) return false;
	const exp = numOrNull(r, 'expires_ms');
	return exp === null || exp > now;
}

export interface Membership {
	faction_id: string;
	server_id: string;
	rank: number;
	on_duty: boolean;
	joined_ms: number;
}

export function membership(db: Db, characterId: string): Membership | null {
	const r = one(db, 'SELECT faction_id, server_id, rank, on_duty, joined_ms FROM faction_members WHERE character_id = $1', [characterId]);
	if (!r) return null;
	return { faction_id: str(r, 'faction_id'), server_id: str(r, 'server_id'), rank: num(r, 'rank'), on_duty: bool(r, 'on_duty'), joined_ms: num(r, 'joined_ms') };
}

export function activeBan(db: Db, userId: string, now: number): { until: number | null; reason: string } | null {
	const r = one(db, 'SELECT until_ms, reason FROM bans WHERE user_id = $1 AND (until_ms IS NULL OR until_ms > $2)', [userId, now]);
	return r ? { until: numOrNull(r, 'until_ms'), reason: str(r, 'reason') } : null;
}

export function requireLevel(c: Character, level: number): void {
	if (c.level < level) fail('level_too_low', `needs level ${level}`);
}
