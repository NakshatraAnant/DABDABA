// Copyright [Working title]. All rights reserved.
//
// Evidence points, retention and warrants (docs/01_Game_design.md "Real police procedure", wanted.json "evidence").

#pragma once

#include "Rules/RulesCommon.h"

#include <string>
#include <vector>

namespace bharat::rules
{
	enum class EEvidenceKind : int
	{
		CctvClip,
		Fingerprint,
		CasingMatch,
		NpcWitness,
		PlayerReport
	};

	const char* EvidenceKindName(EEvidenceKind Kind);

	struct FEvidencePoints
	{
		int CctvClip = 2;
		int Fingerprint = 2;
		int CasingMatch = 1;
		int NpcWitness = 1;
		int PlayerReport = 1;

		int For(EEvidenceKind Kind) const;
	};

	/** Retention in game days. Statements (NPC and player) are kept as long as CCTV, the longest-lived evidence (D-506). */
	struct FEvidenceRetention
	{
		double CctvGameDays = 3.0;
		double FingerprintGameDays = 2.0;
		double CasingGameDays = 2.0;
		double StatementGameDays = 3.0;
		double RealSecondsPerGameDay = 14400.0;

		double SecondsFor(EEvidenceKind Kind) const;
	};

	struct FEvidenceItem
	{
		EEvidenceKind Kind = EEvidenceKind::CctvClip;
		/** Unix seconds when the evidence was created (the crime, the shot, the touch). */
		double CreatedUnix = 0.0;
		/** Camera id, witness id, casing id, reporter id: the same source counts once per case. */
		std::string SourceId;
	};

	bool IsEvidenceExpired(const FEvidenceItem& Item, double NowUnix, const FEvidenceRetention& Retention);

	/** Points of the unexpired evidence of one case; each (kind, source) pair counts once. */
	int CaseEvidencePoints(const std::vector<FEvidenceItem>& Items, double NowUnix, const FEvidencePoints& Points, const FEvidenceRetention& Retention);

	/** Removes expired items. Returns how many were removed. */
	int PurgeExpiredEvidence(std::vector<FEvidenceItem>& Items, double NowUnix, const FEvidenceRetention& Retention);

	/** The NPC judge grants a warrant at warrant_min_evidence_points or more. */
	bool IsWarrantGranted(int Points, int MinPoints);

	/** Whether an NPC witness reports: Roll01 is a uniform random number in [0, 1). */
	bool DoesWitnessReport(double Roll01, double ChancePercent);

	bool IsWithinWitnessRadius(double DistanceM, double RadiusM);
}
