// Copyright DABDABA. All rights reserved.
//
// Points and retention mirror data/tables/wanted.json "evidence".

#include "DabdabaTest.h"
#include "Rules/EvidenceRules.h"

using namespace dabdaba::rules;

namespace
{
	constexpr double Day = 14400.0;
}

DABDABA_TEST(EvidenceRules, PointsAndWarrantThreshold)
{
	const FEvidencePoints Points;
	const FEvidenceRetention Retention;
	std::vector<FEvidenceItem> Items;
	Items.push_back({EEvidenceKind::NpcWitness, 0, "npc_1"});
	DABDABA_CHECK_EQ(CaseEvidencePoints(Items, 10, Points, Retention), 1);
	DABDABA_CHECK(!IsWarrantGranted(1, 3));
	Items.push_back({EEvidenceKind::CctvClip, 0, "cam_7"});
	DABDABA_CHECK_EQ(CaseEvidencePoints(Items, 10, Points, Retention), 3);
	DABDABA_CHECK(IsWarrantGranted(3, 3));
	// The same camera twice counts once.
	Items.push_back({EEvidenceKind::CctvClip, 5, "cam_7"});
	DABDABA_CHECK_EQ(CaseEvidencePoints(Items, 10, Points, Retention), 3);
	Items.push_back({EEvidenceKind::Fingerprint, 0, "veh_3"});
	Items.push_back({EEvidenceKind::CasingMatch, 0, "casing_1"});
	Items.push_back({EEvidenceKind::PlayerReport, 0, "char_9"});
	DABDABA_CHECK_EQ(CaseEvidencePoints(Items, 10, Points, Retention), 7);
	DABDABA_CHECK(!IsWarrantGranted(10, 0));
	DABDABA_CHECK_EQ(std::string(EvidenceKindName(EEvidenceKind::CasingMatch)), std::string("casing_match"));
}

DABDABA_TEST(EvidenceRules, RetentionByGameDays)
{
	const FEvidencePoints Points;
	const FEvidenceRetention Retention;
	std::vector<FEvidenceItem> Items = {
		{EEvidenceKind::CctvClip, 0, "cam"},
		{EEvidenceKind::Fingerprint, 0, "veh"},
		{EEvidenceKind::CasingMatch, 0, "casing"},
		{EEvidenceKind::NpcWitness, 0, "npc"},
	};
	DABDABA_CHECK_EQ(CaseEvidencePoints(Items, 2 * Day - 1, Points, Retention), 6);
	// Fingerprints and casings last two game days, CCTV and statements three.
	DABDABA_CHECK_EQ(CaseEvidencePoints(Items, 2 * Day, Points, Retention), 3);
	DABDABA_CHECK_EQ(CaseEvidencePoints(Items, 3 * Day, Points, Retention), 0);
	DABDABA_CHECK_EQ(PurgeExpiredEvidence(Items, 2 * Day, Retention), 2);
	DABDABA_CHECK_EQ(static_cast<int>(Items.size()), 2);
	DABDABA_CHECK(!IsEvidenceExpired(Items[0], 3 * Day - 1, Retention));
	DABDABA_CHECK(IsEvidenceExpired(Items[0], 3 * Day, Retention));
}

DABDABA_TEST(EvidenceRules, Witnesses)
{
	DABDABA_CHECK(DoesWitnessReport(0.0, 60));
	DABDABA_CHECK(DoesWitnessReport(0.599, 60));
	DABDABA_CHECK(!DoesWitnessReport(0.6, 60));
	DABDABA_CHECK(!DoesWitnessReport(0.0, 0));
	DABDABA_CHECK(IsWithinWitnessRadius(25, 25));
	DABDABA_CHECK(!IsWithinWitnessRadius(25.1, 25));
}
