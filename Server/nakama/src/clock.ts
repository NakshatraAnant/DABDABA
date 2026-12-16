// One source of "now" and randomness so tests can drive time (cooldowns, game days, rotations) and
// robbery rolls deterministically. Production uses the wall clock and Math.random.

let nowFn: () => number = () => Date.now();
let randomFn: () => number = () => Math.random();

export function nowMs(): number {
	return nowFn();
}

export function random(): number {
	return randomFn();
}

export function setClock(fn: (() => number) | null): void {
	nowFn = fn || (() => Date.now());
}

export function setRandom(fn: (() => number) | null): void {
	randomFn = fn || (() => Math.random());
}

/** Integer in [min, max], inclusive. */
export function randomInt(min: number, max: number): number {
	if (max <= min) return min;
	return min + Math.floor(random() * (max - min + 1));
}
