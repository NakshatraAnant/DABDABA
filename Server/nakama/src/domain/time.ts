// Calendar rules: IST days for daily limits and claims, game days (D-020: 1 game day = 14,400 real
// seconds, game midnight on real 00:00/04:00/.../20:00 IST), the Monday 10:00 IST store rotation,
// and season numbering.
import { C } from './content';

export const IST_OFFSET_MS = 19800 * 1000;
export const DAY_MS = 86400 * 1000;
export const WEEK_MS = 7 * DAY_MS;

export function gameDayMs(): number {
	return C.economy.time.real_seconds_per_game_day * 1000;
}

export function gameDaysToMs(days: number): number {
	return Math.round(days * gameDayMs());
}

/** IST calendar date `YYYY-MM-DD` for an instant. */
export function istDay(ms: number): string {
	const d = new Date(ms + IST_OFFSET_MS);
	const m = d.getUTCMonth() + 1;
	const day = d.getUTCDate();
	return `${d.getUTCFullYear()}-${m < 10 ? '0' : ''}${m}-${day < 10 ? '0' : ''}${day}`;
}

/** The current IST calendar year (used for age from birth year). */
export function istYear(ms: number): number {
	return new Date(ms + IST_OFFSET_MS).getUTCFullYear();
}

/** Start of the next IST day, epoch ms. */
export function nextIstMidnight(ms: number): number {
	return Math.floor((ms + IST_OFFSET_MS) / DAY_MS) * DAY_MS + DAY_MS - IST_OFFSET_MS;
}

/** Game hour of day in [0, 24): game time runs 24 / (game day length in hours) times faster. */
export function gameHour(ms: number): number {
	const len = gameDayMs();
	const into = ((ms + IST_OFFSET_MS) % len + len) % len;
	return (into / len) * 24;
}

/** True when `hour` falls in [start, end) with wrap-around past midnight. */
export function inHourWindow(hour: number, window: [number, number]): boolean {
	const [start, end] = window;
	if (start === end) return false;
	return start < end ? hour >= start && hour < end : hour >= start || hour < end;
}

const WEEKDAYS = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];

/** Epoch ms when the store rotation week containing `ms` began (store.json rotation, IST). */
export function rotationWeekStart(ms: number): number {
	const weekday = WEEKDAYS.indexOf(C.store.rotation.weekday);
	const hour = C.store.rotation.hour_ist;
	const local = ms + IST_OFFSET_MS;
	const dayStart = Math.floor(local / DAY_MS) * DAY_MS;
	const dow = new Date(dayStart).getUTCDay();
	let start = dayStart - ((dow - weekday + 7) % 7) * DAY_MS + hour * 3600 * 1000;
	if (start > local) start -= WEEK_MS;
	return start - IST_OFFSET_MS;
}

/** Monotonic rotation week number (weeks since the epoch rotation), used to seed the featured set. */
export function rotationWeekIndex(ms: number): number {
	return Math.floor(rotationWeekStart(ms) / WEEK_MS);
}

/**
 * Season number. Seasons run season_pass.season_weeks weeks from `seasonOneStartMs`, which comes from
 * the DABDABA_SEASON1_START env (ISO date-time) and defaults to the first rotation of launch month.
 */
export const DEFAULT_SEASON1_START = '2026-12-14T10:00:00+05:30';

export function seasonNumber(ms: number, seasonOneStartMs: number): number {
	const len = C.store.season_pass.season_weeks * WEEK_MS;
	if (ms < seasonOneStartMs) return 1;
	return Math.floor((ms - seasonOneStartMs) / len) + 1;
}

export function seasonEndsMs(season: number, seasonOneStartMs: number): number {
	return seasonOneStartMs + season * C.store.season_pass.season_weeks * WEEK_MS;
}
