// Age rules. Accounts are 18+ only (D-803). Only the birth year is collected, so ages are bounded: in
// calendar year Y someone born in B is Y-B-1 or Y-B years old. Sign-up needs the lower bound to be 18,
// because the year alone cannot show that this year's birthday has already passed.
export const MIN_AGE = 18;

export interface AgeBounds {
	min: number;
	max: number;
}

export function ageBounds(birthYear: number, currentYear: number): AgeBounds {
	return { min: currentYear - birthYear - 1, max: currentYear - birthYear };
}

/** Allowed to sign up: certainly 18 or older. */
export function meetsMinimumAge(birthYear: number, currentYear: number): boolean {
	return ageBounds(birthYear, currentYear).min >= MIN_AGE;
}
