// The story graph as the backend sees it (data/tables/campaign.json): what is open, what comes next inside a mission,
// and which ending fits. Pure functions; rpc/campaign.ts reads and writes the database.
import { C, CampaignEnding, CampaignMission, CampaignObjective } from './content';

/** Where a player stands. */
export interface StoryState {
	done: { [mission: string]: true };
	flags: { [flag: string]: true };
	choices: { [choice: string]: string };
}

export const ONLINE_CITY = 'online_city';

export const storyMission = (id: string): CampaignMission | undefined => C.campaign.missions.find((m) => m.id === id);
export const chapterFor = (historyMission: string): CampaignMission | undefined => C.campaign.missions.find((m) => m.history_mission === historyMission);

export function isOpen(m: CampaignMission, s: StoryState): boolean {
	return m.playable && m.requires.every((r) => s.done[r] === true);
}

/** Missions whose completion opens something ("online_city", "bahi_app"). */
export function unlockedBy(what: string, s: StoryState): boolean {
	return C.campaign.missions.some((m) => m.unlocks.indexOf(what) >= 0 && s.done[m.id] === true);
}

export type StepProblem = 'objective_not_found' | 'story_out_of_order' | 'story_too_fast';

/**
 * Whether an objective may reach `count` now. Objectives run in file order; an optional one may be skipped, and may be
 * finished as long as the mission is still running. Finishing one takes at least its shortest possible time.
 */
export function checkStep(m: CampaignMission, reached: { [objective: string]: number }, objectiveId: string, count: number, msSinceLastStep: number): StepProblem | null {
	const i = m.objectives.findIndex((o) => o.id === objectiveId);
	if (i < 0) return 'objective_not_found';
	for (const before of m.objectives.slice(0, i)) if (!before.optional && !isFinished(before, reached)) return 'story_out_of_order';
	const o = m.objectives[i] as CampaignObjective;
	if (count >= o.count && !isFinished(o, reached) && msSinceLastStep < (o.min_seconds || 0) * 1000) return 'story_too_fast';
	return null;
}

export function isFinished(o: CampaignObjective, reached: { [objective: string]: number }): boolean {
	return (reached[o.id] || 0) >= o.count;
}

export function isMissionFinished(m: CampaignMission, reached: { [objective: string]: number }): boolean {
	return m.objectives.every((o) => o.optional === true || isFinished(o, reached));
}

/** The ending with the most matching conditions, so "house saved" wins over "name cleared". */
export function endingFor(s: StoryState): CampaignEnding | null {
	const fits = C.campaign.endings.filter((e) => s.choices[e.choice] === e.option && e.requires_flags.every((f) => s.flags[f] === true));
	fits.sort((a, b) => b.requires_flags.length - a.requires_flags.length);
	return fits[0] || null;
}
