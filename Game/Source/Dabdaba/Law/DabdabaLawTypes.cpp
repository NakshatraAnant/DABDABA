// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaLawTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Law/DabdabaGameplayHelpers.h"

DEFINE_LOG_CATEGORY(LogDabdabaLaw);

DABDABA_REGISTER_CONTENT_TABLE("FirLevels", FDabdabaFirLevelRow, "FirLevels.json");
DABDABA_REGISTER_CONTENT_TABLE("Crimes", FDabdabaCrimeRow, "Crimes.json");
DABDABA_REGISTER_CONTENT_TABLE("Heists", FDabdabaHeistRow, "Heists.json");
DABDABA_REGISTER_CONTENT_TABLE("LawRules", FDabdabaLawRulesRow, "LawRules.json");

namespace DabdabaLaw
{
	const FDabdabaLawRulesRow& GetLawRules(const UObject* WorldContext)
	{
		static const FDabdabaLawRulesRow Fallback;
		if (const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(WorldContext))
		{
			if (const UDataTable* Table = Content->GetTable(DabdabaLawTables::LawRules))
			{
				if (const FDabdabaLawRulesRow* Row = Table->FindRow<FDabdabaLawRulesRow>(DabdabaLawTables::RowDefault, TEXT("GetLawRules"), false))
				{
					return *Row;
				}
			}
		}
		// The defaults equal wanted.json, so play follows the design until the single-row table is generated.
		return Fallback;
	}

	dabdaba::rules::FFirLevelTable ToFirTable(const TArray<const FDabdabaFirLevelRow*>& Rows)
	{
		dabdaba::rules::FFirLevelTable Table;
		for (const FDabdabaFirLevelRow* Row : Rows)
		{
			if (!Row)
			{
				continue;
			}
			dabdaba::rules::FFirLevelRule Rule;
			Rule.Level = Row->Level;
			Rule.ClearOutOfSightS = Row->ClearOutOfSightS;
			Rule.NpcUnits = Row->NpcUnits;
			Rule.bNotifyPlayerPolice = Row->bNotifyPlayerPolice;
			Rule.bRoadblocks = Row->bRoadblocks;
			Rule.SpecialUnitMinRank = Row->SpecialUnitMinRank;
			Rule.bServerWideAlert = Row->bServerWideAlert;
			Rule.BailItem = TCHAR_TO_UTF8(*Row->BailItem);
			Rule.JailMinutes = Row->JailMinutes;
			Table.push_back(Rule);
		}
		return Table;
	}

	dabdaba::rules::FFirLevelTable BuildFirTable(const UObject* WorldContext)
	{
		const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(WorldContext);
		return Content ? ToFirTable(Content->GetAllRows<FDabdabaFirLevelRow>(DabdabaLawTables::FirLevels)) : dabdaba::rules::FFirLevelTable();
	}

	dabdaba::rules::FEscalationRules BuildEscalation(const UObject* WorldContext)
	{
		const FDabdabaLawRulesRow& Rules = GetLawRules(WorldContext);
		dabdaba::rules::FEscalationRules Out;
		Out.RepeatLevel4CountForLevel5 = Rules.EscalationRepeatLevel4CountForLevel5;
		Out.WindowGameDays = Rules.EscalationWindowGameDays;
		Out.RealSecondsPerGameDay = DabdabaEconomy::GetEconomyRules(WorldContext).TimeRealSecondsPerGameDay;
		return Out;
	}

	dabdaba::rules::FEvidencePoints BuildEvidencePoints(const FDabdabaLawRulesRow& Rules)
	{
		dabdaba::rules::FEvidencePoints Points;
		Points.CctvClip = Rules.EvidenceEvidencePointsCctvClip;
		Points.Fingerprint = Rules.EvidenceEvidencePointsFingerprint;
		Points.CasingMatch = Rules.EvidenceEvidencePointsCasingMatch;
		Points.NpcWitness = Rules.EvidenceEvidencePointsNpcWitness;
		Points.PlayerReport = Rules.EvidenceEvidencePointsPlayerReport;
		return Points;
	}

	dabdaba::rules::FEvidenceRetention BuildEvidenceRetention(const FDabdabaLawRulesRow& Rules, double RealSecondsPerGameDay)
	{
		dabdaba::rules::FEvidenceRetention Retention;
		Retention.CctvGameDays = Rules.EvidenceCctvRetentionGameDays;
		Retention.FingerprintGameDays = Rules.EvidenceFingerprintRetentionGameDays;
		Retention.CasingGameDays = Rules.EvidenceCasingRetentionGameDays;
		Retention.StatementGameDays = Rules.EvidenceCctvRetentionGameDays;
		Retention.RealSecondsPerGameDay = RealSecondsPerGameDay;
		return Retention;
	}

	dabdaba::rules::FHeistRules ToHeistRules(const FDabdabaHeistRow& Row, double RealSecondsPerGameDay)
	{
		dabdaba::rules::FHeistRules Rules;
		for (const FString& Stage : Row.Stages)
		{
			Rules.Stages.push_back(TCHAR_TO_UTF8(*Stage));
		}
		Rules.PoliceAlertStage = TCHAR_TO_UTF8(*Row.PoliceAlertStage);
		Rules.CrewMin = Row.CrewMin;
		Rules.CrewMax = Row.CrewMax;
		Rules.MinPoliceOnline = Row.MinPoliceOnline;
		Rules.MinCrewLevel = Row.MinCrewLevel;
		Rules.CooldownGameDays = Row.CooldownGameDays;
		Rules.RealSecondsPerGameDay = RealSecondsPerGameDay;
		return Rules;
	}

	dabdaba::rules::EEvidenceKind ToRules(EDabdabaEvidenceKind Kind)
	{
		switch (Kind)
		{
		case EDabdabaEvidenceKind::CctvClip: return dabdaba::rules::EEvidenceKind::CctvClip;
		case EDabdabaEvidenceKind::Fingerprint: return dabdaba::rules::EEvidenceKind::Fingerprint;
		case EDabdabaEvidenceKind::CasingMatch: return dabdaba::rules::EEvidenceKind::CasingMatch;
		case EDabdabaEvidenceKind::NpcWitness: return dabdaba::rules::EEvidenceKind::NpcWitness;
		case EDabdabaEvidenceKind::PlayerReport: return dabdaba::rules::EEvidenceKind::PlayerReport;
		}
		return dabdaba::rules::EEvidenceKind::NpcWitness;
	}

	const FDabdabaCrimeRow* FindCrime(const UObject* WorldContext, FName CrimeId)
	{
		const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(WorldContext);
		return Content ? Content->FindRow<FDabdabaCrimeRow>(DabdabaLawTables::Crimes, CrimeId) : nullptr;
	}

	const FDabdabaHeistRow* FindHeist(const UObject* WorldContext, FName HeistId)
	{
		const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(WorldContext);
		return Content ? Content->FindRow<FDabdabaHeistRow>(DabdabaLawTables::Heists, HeistId) : nullptr;
	}
}
