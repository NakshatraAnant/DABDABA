// Age rules. The game is rated 16+; only the birth year is collected (no full date), so ages are
// bounded: in calendar year Y someone born in B is B..B+1 years short of Y-B. "Adult" needs the
// lower bound to be 18, and voice additionally needs a verified adult (D-035).
export const MIN_AGE = 16;
export const ADULT_AGE = 18;

export interface AgeBounds {
	min: number;
	max: number;
}

export function ageBounds(birthYear: number, currentYear: number): AgeBounds {
	return { min: currentYear - birthYear - 1, max: currentYear - birthYear };
}

/** Allowed to play: turns at least 16 during the current calendar year. */
export function meetsMinimumAge(birthYear: number, currentYear: number): boolean {
	return ageBounds(birthYear, currentYear).max >= MIN_AGE;
}

/** Certainly 18 or older, from the birth year alone. */
export function isAdult(birthYear: number, currentYear: number): boolean {
	return ageBounds(birthYear, currentYear).min >= ADULT_AGE;
}

export function voiceEligible(birthYear: number, currentYear: number, verifiedAdult: boolean): boolean {
	return verifiedAdult && isAdult(birthYear, currentYear);
}
