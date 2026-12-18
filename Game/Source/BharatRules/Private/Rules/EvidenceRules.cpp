// Copyright [Working title]. All rights reserved.

#include "Rules/EvidenceRules.h"

#include <algorithm>
#include <set>
#include <utility>

namespace bharat::rules
{
	const char* EvidenceKindName(EEvidenceKind Kind)
	{
		switch (Kind)
		{
		case EEvidenceKind::CctvClip: return "cctv_clip";
		case EEvidenceKind::Fingerprint: return "fingerprint";
		case EEvidenceKind::CasingMatch: return "casing_match";
		case EEvidenceKind::NpcWitness: return "npc_witness";
		case EEvidenceKind::PlayerReport: return "player_report";
		}
		return "unknown";
	}

	int FEvidencePoints::For(EEvidenceKind Kind) const
	{
		switch (Kind)
		{
		case EEvidenceKind::CctvClip: return CctvClip;
		case EEvidenceKind::Fingerprint: return Fingerprint;
		case EEvidenceKind::CasingMatch: return CasingMatch;
		case EEvidenceKind::NpcWitness: return NpcWitness;
		case EEvidenceKind::PlayerReport: return PlayerReport;
		}
		return 0;
	}

	double FEvidenceRetention::SecondsFor(EEvidenceKind Kind) const
	{
		double Days = StatementGameDays;
		switch (Kind)
		{
		case EEvidenceKind::CctvClip: Days = CctvGameDays; break;
		case EEvidenceKind::Fingerprint: Days = FingerprintGameDays; break;
		case EEvidenceKind::CasingMatch: Days = CasingGameDays; break;
		case EEvidenceKind::NpcWitness:
		case EEvidenceKind::PlayerReport: Days = StatementGameDays; break;
		}
		return Days * RealSecondsPerGameDay;
	}

	bool IsEvidenceExpired(const FEvidenceItem& Item, double NowUnix, const FEvidenceRetention& Retention)
	{
		return NowUnix - Item.CreatedUnix >= Retention.SecondsFor(Item.Kind);
	}

	int CaseEvidencePoints(const std::vector<FEvidenceItem>& Items, double NowUnix, const FEvidencePoints& Points, const FEvidenceRetention& Retention)
	{
		std::set<std::pair<int, std::string>> Seen;
		int Total = 0;
		for (const FEvidenceItem& Item : Items)
		{
			if (IsEvidenceExpired(Item, NowUnix, Retention))
			{
				continue;
			}
			if (!Seen.insert({static_cast<int>(Item.Kind), Item.SourceId}).second)
			{
				continue;
			}
			Total += std::max(0, Points.For(Item.Kind));
		}
		return Total;
	}

	int PurgeExpiredEvidence(std::vector<FEvidenceItem>& Items, double NowUnix, const FEvidenceRetention& Retention)
	{
		const std::size_t Before = Items.size();
		Items.erase(std::remove_if(Items.begin(), Items.end(), [&](const FEvidenceItem& Item) { return IsEvidenceExpired(Item, NowUnix, Retention); }), Items.end());
		return static_cast<int>(Before - Items.size());
	}

	bool IsWarrantGranted(int Points, int MinPoints)
	{
		return Points >= MinPoints && MinPoints > 0;
	}

	bool DoesWitnessReport(double Roll01, double ChancePercent)
	{
		return Roll01 < Clamp(ChancePercent, 0.0, 100.0) / 100.0;
	}

	bool IsWithinWitnessRadius(double DistanceM, double RadiusM)
	{
		return DistanceM >= 0.0 && DistanceM <= RadiusM;
	}
}
