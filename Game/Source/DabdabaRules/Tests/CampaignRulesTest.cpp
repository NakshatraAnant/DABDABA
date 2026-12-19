// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/CampaignRules.h"

using namespace dabdaba::rules::story;

namespace
{
	FStoryObjective Step(const char* Id, int Count, bool bOptional = false, bool bCheckpoint = false)
	{
		FStoryObjective Objective;
		Objective.Id = Id;
		Objective.Kind = "reach";
		Objective.Count = Count;
		Objective.bOptional = bOptional;
		Objective.bCheckpoint = bCheckpoint;
		return Objective;
	}

	std::vector<FStoryMission> Graph()
	{
		return {
			{"one", true, false, {}, {Step("a", 1, false, true), Step("b", 3)}},
			{"chapter", true, true, {"one"}, {Step("c", 1)}},
			{"two", true, false, {"one", "chapter"}, {Step("d", 1, false, true), Step("e", 2, true), Step("f", 1)}},
			{"later", false, false, {"two"}, {Step("g", 1)}},
		};
	}
}

DABDABA_TEST(Campaign, MissionsOpenInOrder)
{
	const std::vector<FStoryMission> Missions = Graph();
	DABDABA_CHECK(ValidateGraph(Missions).empty());
	DABDABA_CHECK_EQ(NextMission(Missions, {})->Id, std::string("one"));
	DABDABA_CHECK_EQ(NextMission(Missions, {"one"})->Id, std::string("chapter"));
	DABDABA_CHECK_EQ(NextMission(Missions, {"one", "chapter"})->Id, std::string("two"));
	DABDABA_CHECK(NextMission(Missions, {"one", "chapter", "two"}) == nullptr);
	DABDABA_CHECK(!IsMissionOpen(*FindMission(Missions, "later"), {"two"}));
}

DABDABA_TEST(Campaign, ObjectivesRunInOrderAndOptionalOnesCanBeSkipped)
{
	const std::vector<FStoryMission> Missions = Graph();
	const FStoryMission& Two = *FindMission(Missions, "two");
	FReached Reached;
	DABDABA_CHECK_EQ(AddProgress(Two, Reached, "f", 1), -1);
	DABDABA_CHECK_EQ(AddProgress(Two, Reached, "d", 1), 1);
	DABDABA_CHECK_EQ(ActiveObjectives(Two, Reached).size(), std::size_t(2));
	DABDABA_CHECK_EQ(AddProgress(Two, Reached, "e", 1), 1);
	DABDABA_CHECK_EQ(AddProgress(Two, Reached, "f", 1), 1);
	DABDABA_CHECK(IsMissionDone(Two, Reached));
	DABDABA_CHECK_EQ(AddProgress(Two, Reached, "e", 1), -1);
}

DABDABA_TEST(Campaign, ProgressStopsAtTheGoalAndIgnoresNonsense)
{
	const std::vector<FStoryMission> Missions = Graph();
	FReached Reached{{"a", 1}};
	DABDABA_CHECK_EQ(AddProgress(Missions[0], Reached, "b", 0), -1);
	DABDABA_CHECK_EQ(AddProgress(Missions[0], Reached, "b", -5), -1);
	DABDABA_CHECK_EQ(AddProgress(Missions[0], Reached, "b", 2), 2);
	DABDABA_CHECK_EQ(AddProgress(Missions[0], Reached, "b", 2147483647), 3);
	DABDABA_CHECK(IsMissionDone(Missions[0], Reached));
}

DABDABA_TEST(Campaign, AFailureOnlyCostsTheRunningObjective)
{
	const std::vector<FStoryMission> Missions = Graph();
	FReached Reached;
	DABDABA_CHECK_EQ(FailBack(Missions[0], Reached), std::string());
	AddProgress(Missions[0], Reached, "a", 1);
	AddProgress(Missions[0], Reached, "b", 2);
	DABDABA_CHECK_EQ(FailBack(Missions[0], Reached), std::string("a"));
	DABDABA_CHECK_EQ(Reached.count("b"), std::size_t(0));
	DABDABA_CHECK_EQ(Reached["a"], 1);
}

DABDABA_TEST(Campaign, TheEndingFollowsFromTheChoiceAndTheEvidence)
{
	const std::vector<FStoryEnding> Endings = {{"cleared", "plate", "refuse", {"exposed"}}, {"saved", "plate", "refuse", {"exposed", "deed"}}, {"deal", "plate", "sell", {}}};
	DABDABA_CHECK_EQ(FindEnding(Endings, {{"plate", "refuse"}}, {"exposed", "deed"})->Id, std::string("saved"));
	DABDABA_CHECK_EQ(FindEnding(Endings, {{"plate", "refuse"}}, {"exposed"})->Id, std::string("cleared"));
	DABDABA_CHECK_EQ(FindEnding(Endings, {{"plate", "sell"}}, {"exposed", "deed"})->Id, std::string("deal"));
	DABDABA_CHECK(FindEnding(Endings, {}, {"exposed"}) == nullptr);
}

DABDABA_TEST(Campaign, ABrokenGraphIsReported)
{
	std::vector<FStoryMission> Missions = Graph();
	Missions[0].Requires = {"two"};
	DABDABA_CHECK(!ValidateGraph(Missions).empty());
	Missions = Graph();
	Missions[1].Requires = {"nowhere"};
	DABDABA_CHECK_EQ(ValidateGraph(Missions).size(), std::size_t(1));
	Missions = Graph();
	Missions[1].Requires = {"later"};
	Missions[3].Requires = {};
	DABDABA_CHECK_EQ(ValidateGraph(Missions).size(), std::size_t(1));
	Missions = Graph();
	Missions[3].Objectives = {};
	DABDABA_CHECK_EQ(ValidateGraph(Missions).size(), std::size_t(1));
}
