// Copyright DABDABA. All rights reserved.

#include "Rules/CampaignRules.h"

#include <algorithm>
#include <cstddef>
#include <functional>

namespace dabdaba::rules::story
{
	const FStoryMission* FindMission(const std::vector<FStoryMission>& Missions, const std::string& Id)
	{
		for (const FStoryMission& Mission : Missions)
		{
			if (Mission.Id == Id)
			{
				return &Mission;
			}
		}
		return nullptr;
	}

	bool IsMissionOpen(const FStoryMission& Mission, const std::set<std::string>& Done)
	{
		return Mission.bPlayable && std::all_of(Mission.Requires.begin(), Mission.Requires.end(), [&Done](const std::string& Id) { return Done.count(Id) > 0; });
	}

	const FStoryMission* NextMission(const std::vector<FStoryMission>& Missions, const std::set<std::string>& Done)
	{
		for (const FStoryMission& Mission : Missions)
		{
			if (Done.count(Mission.Id) == 0 && IsMissionOpen(Mission, Done))
			{
				return &Mission;
			}
		}
		return nullptr;
	}

	bool IsObjectiveDone(const FStoryObjective& Objective, const FReached& Reached)
	{
		const auto Found = Reached.find(Objective.Id);
		return Found != Reached.end() && Found->second >= Objective.Count;
	}

	bool IsMissionDone(const FStoryMission& Mission, const FReached& Reached)
	{
		return CurrentObjective(Mission, Reached) < 0;
	}

	int CurrentObjective(const FStoryMission& Mission, const FReached& Reached)
	{
		for (std::size_t Index = 0; Index < Mission.Objectives.size(); ++Index)
		{
			if (!Mission.Objectives[Index].bOptional && !IsObjectiveDone(Mission.Objectives[Index], Reached))
			{
				return static_cast<int>(Index);
			}
		}
		return -1;
	}

	std::vector<int> ActiveObjectives(const FStoryMission& Mission, const FReached& Reached)
	{
		std::vector<int> Active;
		const int Current = CurrentObjective(Mission, Reached);
		for (int Index = 0; Index <= Current; ++Index)
		{
			if (!IsObjectiveDone(Mission.Objectives[static_cast<std::size_t>(Index)], Reached))
			{
				Active.push_back(Index);
			}
		}
		return Active;
	}

	int AddProgress(const FStoryMission& Mission, FReached& Reached, const std::string& ObjectiveId, int Amount)
	{
		if (Amount <= 0)
		{
			return -1;
		}
		for (const int Index : ActiveObjectives(Mission, Reached))
		{
			const FStoryObjective& Objective = Mission.Objectives[static_cast<std::size_t>(Index)];
			if (Objective.Id == ObjectiveId)
			{
				int& Count = Reached[Objective.Id];
				// Compared this way round so that a huge amount cannot overflow.
				Count = Amount >= Objective.Count - Count ? Objective.Count : Count + Amount;
				return Count;
			}
		}
		return -1;
	}

	std::string FailBack(const FStoryMission& Mission, FReached& Reached)
	{
		const int Current = CurrentObjective(Mission, Reached);
		std::string Checkpoint;
		for (int Index = 0; Index < Current; ++Index)
		{
			const FStoryObjective& Objective = Mission.Objectives[static_cast<std::size_t>(Index)];
			if (Objective.bCheckpoint && IsObjectiveDone(Objective, Reached))
			{
				Checkpoint = Objective.Id;
			}
		}
		if (Current >= 0)
		{
			Reached.erase(Mission.Objectives[static_cast<std::size_t>(Current)].Id);
		}
		return Checkpoint;
	}

	const FStoryEnding* FindEnding(const std::vector<FStoryEnding>& Endings, const std::map<std::string, std::string>& Choices, const std::set<std::string>& Flags)
	{
		const FStoryEnding* Best = nullptr;
		for (const FStoryEnding& Ending : Endings)
		{
			const auto Chosen = Choices.find(Ending.Choice);
			const bool bFits = Chosen != Choices.end() && Chosen->second == Ending.Option
				&& std::all_of(Ending.RequiresFlags.begin(), Ending.RequiresFlags.end(), [&Flags](const std::string& Flag) { return Flags.count(Flag) > 0; });
			if (bFits && (!Best || Ending.RequiresFlags.size() > Best->RequiresFlags.size()))
			{
				Best = &Ending;
			}
		}
		return Best;
	}

	std::vector<std::string> ValidateGraph(const std::vector<FStoryMission>& Missions)
	{
		std::vector<std::string> Problems;
		std::map<std::string, int> State;
		std::set<std::string> ObjectiveIds;
		for (const FStoryMission& Mission : Missions)
		{
			if (!State.emplace(Mission.Id, 0).second)
			{
				Problems.push_back(Mission.Id + ": duplicate mission");
			}
			if (std::none_of(Mission.Objectives.begin(), Mission.Objectives.end(), [](const FStoryObjective& O) { return !O.bOptional; }))
			{
				Problems.push_back(Mission.Id + ": nothing has to be done");
			}
			for (const FStoryObjective& Objective : Mission.Objectives)
			{
				if (!ObjectiveIds.insert(Objective.Id).second || Objective.Count < 1)
				{
					Problems.push_back(Mission.Id + "/" + Objective.Id + ": duplicate id or bad count");
				}
			}
			for (const std::string& Id : Mission.Requires)
			{
				const FStoryMission* Before = FindMission(Missions, Id);
				if (!Before)
				{
					Problems.push_back(Mission.Id + ": requires unknown mission " + Id);
				}
				else if (Mission.bPlayable && !Before->bPlayable)
				{
					Problems.push_back(Mission.Id + ": waits for " + Id + ", which cannot be played");
				}
			}
		}
		const std::function<void(const FStoryMission&)> Visit = [&](const FStoryMission& Mission)
		{
			const int Seen = State[Mission.Id];
			if (Seen == 2)
			{
				return;
			}
			if (Seen == 1)
			{
				Problems.push_back(Mission.Id + ": requires itself");
				return;
			}
			State[Mission.Id] = 1;
			for (const std::string& Id : Mission.Requires)
			{
				if (const FStoryMission* Before = FindMission(Missions, Id))
				{
					Visit(*Before);
				}
			}
			State[Mission.Id] = 2;
		};
		for (const FStoryMission& Mission : Missions)
		{
			Visit(Mission);
		}
		return Problems;
	}
}
