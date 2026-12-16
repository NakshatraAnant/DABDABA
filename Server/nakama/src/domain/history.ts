// History rewards (docs/05_History_and_heritage.md): badges, guide knowledge and period cosmetics,
// never Cash, Gold, weapons or anything else from the roleplay economy.
import { C, HistoryMission, historyMissions, place } from './content';

/** Hard ceiling on a Flashback party; a mission's own max_players may be lower. */
export const MAX_PARTY = 8;

const WEARABLE_SLOTS = ['outfit', 'accessory', 'headwear', 'footwear'];

export interface ResolvedMission {
	id: string;
	/** Real sites the mission teaches; the first is the one it ends at. */
	place_ids: string[];
	max_players: number;
	/** Only missions whose script is complete ("full") can be started; the others are outlines. */
	startable: boolean;
	badge: string;
	cosmetics: string[];
}

const rewardIds = (m: HistoryMission, kind: string): string[] => m.rewards.filter((r) => r.kind === kind).map((r) => r.id);

/** Only period clothing listed in the same table may be a history reward. */
export function periodCosmeticAllowed(id: string): boolean {
	const list = (C.history_missions && C.history_missions.period_cosmetics) || [];
	return list.some((c) => c.id === id && WEARABLE_SLOTS.indexOf(c.slot) >= 0);
}

/**
 * Finds a row of history_missions.json. A mission that touches a High-sensitivity dataset entry is
 * refused whatever its row says: such entries get nothing beyond their data row (CLAUDE.md).
 */
export function resolveMission(missionId: string): ResolvedMission | null {
	const m = historyMissions().find((r) => r.id === missionId);
	if (!m || m.place_ids.length === 0) return null;
	for (const id of m.place_ids) {
		const p = place(id);
		if (!p || p.sensitivity === 'High') return null;
	}
	return {
		id: m.id,
		place_ids: m.place_ids,
		max_players: Math.min(MAX_PARTY, m.max_players),
		startable: m.status === 'full',
		badge: rewardIds(m, 'badge')[0] || `badge_${m.id}`,
		cosmetics: rewardIds(m, 'period_cosmetic').filter(periodCosmeticAllowed),
	};
}

/** Guide knowledge points for a completion: score (0-100) rounded down to tens, at least 10. */
export function knowledgeFor(score: number): number {
	return Math.max(10, Math.floor(score / 10) * 10);
}
