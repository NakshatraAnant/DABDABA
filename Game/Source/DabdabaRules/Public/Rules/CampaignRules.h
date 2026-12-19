// Copyright DABDABA. All rights reserved.
//
// Story campaign rules (docs/06_Story_campaign.md; data/tables/campaign.json): which missions are open, which objective
// is next, what a failure costs, and which ending fits. The game server runs the story with these; the backend checks
// every step again (Server/nakama/src/domain/campaign.ts) and alone gives rewards.

#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

namespace dabdaba::rules::story
{
	struct FStoryObjective
	{
		std::string Id;
		std::string Kind;
		std::string Target;
		int Count = 1;
		bool bOptional = false;
		bool bCheckpoint = false;
		/** Shortest time a person could need. The backend refuses anything faster. */
		double MinSeconds = 0.0;
	};

	struct FStoryMission
	{
		std::string Id;
		bool bPlayable = false;
		/** A history chapter: it runs on its own session server. */
		bool bHistory = false;
		std::vector<std::string> Requires;
		std::vector<FStoryObjective> Objectives;
	};

	using FReached = std::map<std::string, int>;

	const FStoryMission* FindMission(const std::vector<FStoryMission>& Missions, const std::string& Id);

	/** True when a player who finished Done may start the mission now. */
	bool IsMissionOpen(const FStoryMission& Mission, const std::set<std::string>& Done);

	/** The next mission to show on the map: the first open one in story order that is not done, or null. */
	const FStoryMission* NextMission(const std::vector<FStoryMission>& Missions, const std::set<std::string>& Done);

	bool IsObjectiveDone(const FStoryObjective& Objective, const FReached& Reached);
	bool IsMissionDone(const FStoryMission& Mission, const FReached& Reached);

	/** Index of the objective being played, or -1 when the mission is done. */
	int CurrentObjective(const FStoryMission& Mission, const FReached& Reached);

	/** The current objective and every unfinished optional one before it. */
	std::vector<int> ActiveObjectives(const FStoryMission& Mission, const FReached& Reached);

	/** Adds progress to an active objective. Returns the new count, or -1 when the objective is not active. */
	int AddProgress(const FStoryMission& Mission, FReached& Reached, const std::string& ObjectiveId, int Amount);

	/**
	 * A failure (seen by a guard, knocked out, out of time) sets only the running objective back to zero: finished ones
	 * are saved. Returns the id of the checkpoint objective to restart from, empty for the start of the mission.
	 */
	std::string FailBack(const FStoryMission& Mission, FReached& Reached);

	struct FStoryEnding
	{
		std::string Id;
		std::string Choice;
		std::string Option;
		std::vector<std::string> RequiresFlags;
	};

	/** The fitting ending with the most conditions, or null. */
	const FStoryEnding* FindEnding(const std::vector<FStoryEnding>& Endings, const std::map<std::string, std::string>& Choices, const std::set<std::string>& Flags);

	/** Problems that would lock a player out: unknown requirements, loops, empty missions, playable behind unplayable. */
	std::vector<std::string> ValidateGraph(const std::vector<FStoryMission>& Missions);
}
