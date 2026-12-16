// Text filter for chat and character names. Normalises what players do to dodge filters (case,
// leetspeak, stretched letters, spacing, zero-width characters) and then matches the word lists.
import {
	IMPERSONATION_SQUASHED,
	IMPERSONATION_TOKENS,
	PROFANITY_PREFIXES,
	PROFANITY_TOKENS,
	PUBLIC_FIGURES,
	SLUR_SQUASHED,
	SLUR_TOKENS,
	WORSHIP_NAMES,
} from './wordlists';
import { C } from './content';

const LEET: { [ch: string]: string } = { '0': 'o', '1': 'i', '3': 'e', '4': 'a', '5': 's', '7': 't', '@': 'a', '$': 's', '!': 'i', '8': 'b' };

// Letters: Latin, Devanagari block (includes matras and nukta), plus digits/leet handled above.
const LETTER = /[a-zऀ-ॿ]/;

/** Lower case, strip zero-width characters, undo leetspeak inside words. */
export function normalise(text: string): string {
	const lower = text.toLowerCase().replace(/[​-‍﻿­]/g, '');
	let out = '';
	for (let i = 0; i < lower.length; i++) {
		const ch = lower[i];
		const mapped = LEET[ch];
		// Only treat a digit or symbol as a letter when it sits next to letters ("sh1t"), so "100" stays a number.
		if (mapped !== undefined) {
			const prev = i > 0 ? lower[i - 1] : '';
			const next = i + 1 < lower.length ? lower[i + 1] : '';
			if (LETTER.test(prev) || LETTER.test(next)) {
				out += mapped;
				continue;
			}
		}
		out += ch;
	}
	return out;
}

/** Collapse runs of the same letter ("fuuuuck" -> "fuck"). Applied to both text and lists. */
export function collapse(word: string): string {
	return word.replace(/(.)\1+/g, '$1');
}

export function tokens(text: string): string[] {
	return normalise(text)
		.split(/[^a-zऀ-ॿ\-]+/)
		.map((t) => t.replace(/^-+|-+$/g, ''))
		.filter((t) => t.length > 0);
}

export function squash(text: string): string {
	return collapse(normalise(text).replace(/[^a-zऀ-ॿ]/g, ''));
}

function setOf(words: string[]): { [w: string]: true } {
	const s: { [w: string]: true } = {};
	for (const w of words) {
		s[w] = true;
		s[collapse(w)] = true;
	}
	return s;
}

const slurSet = setOf(SLUR_TOKENS);
const profanitySet = setOf(PROFANITY_TOKENS);
const impersonationSet = setOf(IMPERSONATION_TOKENS);
const slurSquashed = SLUR_SQUASHED.map(collapse);
const profanityPrefixes = PROFANITY_PREFIXES.map(collapse);
const figures = PUBLIC_FIGURES.map(collapse);
const impersonationSquashed = IMPERSONATION_SQUASHED.map(collapse);
const worship = WORSHIP_NAMES.map(collapse);

function inSet(set: { [w: string]: true }, token: string): boolean {
	return set[token] === true || set[collapse(token)] === true;
}

export function containsSlur(text: string): boolean {
	for (const t of tokens(text)) if (inSet(slurSet, t)) return true;
	const sq = squash(text);
	for (const s of slurSquashed) if (sq.indexOf(s) >= 0) return true;
	return false;
}

function isProfaneToken(t: string): boolean {
	if (inSet(profanitySet, t)) return true;
	const c = collapse(t);
	for (const p of profanityPrefixes) if (c.indexOf(p) === 0) return true;
	return false;
}

export function containsProfanity(text: string): boolean {
	return tokens(text).some(isProfaneToken);
}

export interface ChatVerdict {
	blocked: boolean;
	reason: 'slur' | null;
	profanity: boolean;
	/** The message with profane words replaced by asterisks, for readers who filter profanity. */
	masked: string;
}

/** Slurs block the message; profanity is allowed but flagged and a masked copy is attached. */
export function filterChat(text: string): ChatVerdict {
	if (containsSlur(text)) return { blocked: true, reason: 'slur', profanity: false, masked: '' };
	let profanity = false;
	const masked = text.replace(/[^\s.,!?;:"()]+/g, (word) => {
		const parts = tokens(word);
		if (parts.length > 0 && parts.some(isProfaneToken)) {
			profanity = true;
			return '*'.repeat(Math.max(3, word.length));
		}
		return word;
	});
	return { blocked: false, reason: null, profanity, masked };
}

export type NameProblem = 'name_length' | 'name_characters' | 'name_blocked' | 'name_public_figure' | 'name_impersonation';

// Letters (Latin, Devanagari) with single spaces, apostrophes, hyphens or dots between them.
const NAME_RE = /^[A-Za-zऀ-ॿ][A-Za-zऀ-ॿ'.\-]*( [A-Za-zऀ-ॿ][A-Za-zऀ-ॿ'.\-]*)*$/;

export function cleanName(name: string): string {
	return name.replace(/\s+/g, ' ').trim();
}

/** Key used for the per-server uniqueness check: case and spacing do not make a new name. */
export function nameKey(name: string): string {
	return cleanName(name).toLowerCase().replace(/[\s'.\-]/g, '');
}

export function checkName(raw: string): NameProblem | null {
	const name = cleanName(raw);
	const { name_min_length, name_max_length } = C.economy.characters;
	if (name.length < name_min_length || name.length > name_max_length) return 'name_length';
	if (!NAME_RE.test(name)) return 'name_characters';
	if (containsSlur(name) || containsProfanity(name)) return 'name_blocked';
	const sq = squash(name);
	for (const f of figures) if (sq.indexOf(f) >= 0) return 'name_public_figure';
	if (worship.indexOf(sq) >= 0) return 'name_public_figure';
	for (const t of tokens(name)) if (inSet(impersonationSet, t)) return 'name_impersonation';
	for (const s of impersonationSquashed) if (sq.indexOf(s) >= 0) return 'name_impersonation';
	return null;
}
