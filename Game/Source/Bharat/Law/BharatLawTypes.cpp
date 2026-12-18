// Copyright [Working title]. All rights reserved.

#include "Law/BharatLawTypes.h"

#include "Core/BharatContentSubsystem.h"
#include "Economy/BharatEconomyTypes.h"
#include "Law/BharatGameplayHelpers.h"

DEFINE_LOG_CATEGORY(LogBharatLaw);

BHARAT_REGISTER_CONTENT_TABLE("FirLevels", FBharatFirLevelRow, "FirLevels.json");
BHARAT_REGISTER_CONTENT_TABLE("Crimes", FBharatCrimeRow, "Crimes.json");
BHARAT_REGISTER_CONTENT_TABLE("Heists", FBharatHeistRow, "Heists.json");
BHARAT_REGISTER_CONTENT_TABLE("LawRules", FBharatLawRulesRow, "LawRules.json");

namespace BharatLaw
{
	const FBharatLawRulesRow& GetLawRules(const UObject* WorldContext)
	{
		static const FBharatLawRulesRow Fallback;
		if (const UBharatContentSubsystem* Content = BharatGameplay::GetContent(WorldContext))
		{
			if (const UDataTable* Table = Content->GetTable(BharatLawTables::LawRules))
			{
				if (const FBharatLawRulesRow* Row = Table->FindRow<FBharatLawRulesRow>(BharatLawTables::RowDefault, TEXT("GetLawRules"), false))
				{
					return *Row;
				}
			}
		}
		// The defaults equal wanted.json, so play follows the design until the single-row table is generated.
		return Fallback;
	}

	bharat::rules::FFirLevelTable ToFirTable(const TArray<const FBharatFirLevelRow*>& Rows)
	{
		bharat::rules::FFirLevelTable Table;
		for (const FBharatFirLevelRow* Row : Rows)
		{
			if (!Row)
			{
				continue;
			}
			bharat::rules::FFirLevelRule Rule;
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

	bharat::rules::FFirLevelTable BuildFirTable(const UObject* WorldContext)
	{
		const UBharatContentSubsystem* Content = BharatGameplay::GetContent(WorldContext);
		return Content ? ToFirTable(Content->GetAllRows<FBharatFirLevelRow>(BharatLawTables::FirLevels)) : bharat::rules::FFirLevelTable();
	}

	bharat::rules::FEscalationRules BuildEscalation(const UObject* WorldContext)
	{
		const FBharatLawRulesRow& Rules = GetLawRules(WorldContext);
		bharat::rules::FEscalationRules Out;
		Out.RepeatLevel4CountForLevel5 = Rules.EscalationRepeatLevel4CountForLevel5;
		Out.WindowGameDays = Rules.EscalationWindowGameDays;
		Out.RealSecondsPerGameDay = BharatEconomy::GetEconomyRules(WorldContext).TimeRealSecondsPerGameDay;
		return Out;
	}

	bharat::rules::FEvidencePoints BuildEvidencePoints(const FBharatLawRulesRow& Rules)
	{
		bharat::rules::FEvidencePoints Points;
		Points.CctvClip = Rules.EvidenceEvidencePointsCctvClip;
		Points.Fingerprint = Rules.EvidenceEvidencePointsFingerprint;
		Points.CasingMatch = Rules.EvidenceEvidencePointsCasingMatch;
		Points.NpcWitness = Rules.EvidenceEvidencePointsNpcWitness;
		Points.PlayerReport = Rules.EvidenceEvidencePointsPlayerReport;
		return Points;
	}

	bharat::rules::FEvidenceRetention BuildEvidenceRetention(const FBharatLawRulesRow& Rules, double RealSecondsPerGameDay)
	{
		bharat::rules::FEvidenceRetention Retention;
		Retention.CctvGameDays = Rules.EvidenceCctvRetentionGameDays;
		Retention.FingerprintGameDays = Rules.EvidenceFingerprintRetentionGameDays;
		Retention.CasingGameDays = Rules.EvidenceCasingRetentionGameDays;
		Retention.StatementGameDays = Rules.EvidenceCctvRetentionGameDays;
		Retention.RealSecondsPerGameDay = RealSecondsPerGameDay;
		return Retention;
	}

	bharat::rules::FHeistRules ToHeistRules(const FBharatHeistRow& Row, double RealSecondsPerGameDay)
	{
		bharat::rules::FHeistRules Rules;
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

	bharat::rules::EEvidenceKind ToRules(EBharatEvidenceKind Kind)
	{
		switch (Kind)
		{
		case EBharatEvidenceKind::CctvClip: return bharat::rules::EEvidenceKind::CctvClip;
		case EBharatEvidenceKind::Fingerprint: return bharat::rules::EEvidenceKind::Fingerprint;
		case EBharatEvidenceKind::CasingMatch: return bharat::rules::EEvidenceKind::CasingMatch;
		case EBharatEvidenceKind::NpcWitness: return bharat::rules::EEvidenceKind::NpcWitness;
		case EBharatEvidenceKind::PlayerReport: return bharat::rules::EEvidenceKind::PlayerReport;
		}
		return bharat::rules::EEvidenceKind::NpcWitness;
	}

	const FBharatCrimeRow* FindCrime(const UObject* WorldContext, FName CrimeId)
	{
		const UBharatContentSubsystem* Content = BharatGameplay::GetContent(WorldContext);
		return Content ? Content->FindRow<FBharatCrimeRow>(BharatLawTables::Crimes, CrimeId) : nullptr;
	}

	const FBharatHeistRow* FindHeist(const UObject* WorldContext, FName HeistId)
	{
		const UBharatContentSubsystem* Content = BharatGameplay::GetContent(WorldContext);
		return Content ? Content->FindRow<FBharatHeistRow>(BharatLawTables::Heists, HeistId) : nullptr;
	}
}
