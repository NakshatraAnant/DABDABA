// The current season, from DABDABA_SEASON1_START (runtime env, ISO date-time) or the default.
import { DEFAULT_SEASON1_START, seasonEndsMs, seasonNumber } from './domain/time';

export function seasonOneStartMs(env: { [key: string]: string }): number {
	const raw = env['DABDABA_SEASON1_START'];
	const parsed = raw ? Date.parse(raw) : NaN;
	return isFinite(parsed) ? parsed : Date.parse(DEFAULT_SEASON1_START);
}

export function currentSeason(env: { [key: string]: string }, now: number): { season: number; ends_ms: number } {
	const start = seasonOneStartMs(env);
	const season = seasonNumber(now, start);
	return { season, ends_ms: seasonEndsMs(season, start) };
}

/** Guarded upsert that adds season-pass XP inside a ledger group. */
export function passXpAction(userId: string, season: number, xp: number) {
	return {
		sql: `INSERT INTO season_pass (user_id, season, xp) VALUES ($1->>'user_id', ($1->>'season')::int, ($1->>'xp')::bigint)
			ON CONFLICT (user_id, season) DO UPDATE SET xp = season_pass.xp + EXCLUDED.xp`,
		args: { user_id: userId, season, xp },
	};
}
