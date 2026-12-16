// Moderation policy: the strike ladder (docs/01: "a strike system with escalating bans") and the
// actions moderators can take. Each strike escalates to the next rung.
export type ModAction =
	| 'warn'
	| 'mute'
	| 'unmute'
	| 'kick'
	| 'temp_ban'
	| 'perm_ban'
	| 'unban'
	| 'shadow_mute'
	| 'unshadow_mute'
	| 'strike'
	| 'dismiss';

export const MOD_ACTIONS: ModAction[] = ['warn', 'mute', 'unmute', 'kick', 'temp_ban', 'perm_ban', 'unban', 'shadow_mute', 'unshadow_mute', 'strike', 'dismiss'];

export interface Penalty {
	action: 'warn' | 'mute' | 'temp_ban' | 'perm_ban';
	duration_s: number | null;
}

const HOUR = 3600;
const DAY = 24 * HOUR;

/** Penalty for the n-th strike (1-based). */
export function strikePenalty(strikeNumber: number): Penalty {
	if (strikeNumber <= 1) return { action: 'warn', duration_s: null };
	if (strikeNumber === 2) return { action: 'mute', duration_s: DAY };
	if (strikeNumber === 3) return { action: 'temp_ban', duration_s: 3 * DAY };
	if (strikeNumber === 4) return { action: 'temp_ban', duration_s: 7 * DAY };
	return { action: 'perm_ban', duration_s: null };
}

/** Default durations when a moderator picks an action without one. */
export const DEFAULT_MUTE_S = DAY;
export const DEFAULT_TEMP_BAN_S = 3 * DAY;
export const MAX_DURATION_S = 365 * DAY;

/** Actions that add a strike to the player's record. */
export function addsStrike(action: ModAction): boolean {
	return action === 'strike' || action === 'temp_ban' || action === 'perm_ban';
}
