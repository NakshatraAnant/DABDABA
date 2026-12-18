// Copyright [Working title]. All rights reserved.

#include "Jobs/BharatJobTypes.h"

#include "Core/BharatContentSubsystem.h"
#include "Law/BharatGameplayHelpers.h"

#define LOCTEXT_NAMESPACE "BharatJobs"

DEFINE_LOG_CATEGORY(LogBharatJobs);

BHARAT_REGISTER_CONTENT_TABLE("Jobs", FBharatJobRow, "Jobs.json");
BHARAT_REGISTER_CONTENT_TABLE("JobsRules", FBharatJobsRulesRow, "JobsRules.json");

namespace BharatJobs
{
	const FBharatJobsRulesRow& GetJobsRules(const UObject* WorldContext)
	{
		static const FBharatJobsRulesRow Fallback;
		const UBharatContentSubsystem* Content = BharatGameplay::GetContent(WorldContext);
		const UDataTable* Table = Content ? Content->GetTable(BharatJobTables::JobsRules) : nullptr;
		const FBharatJobsRulesRow* Row = Table ? Table->FindRow<FBharatJobsRulesRow>(BharatJobTables::RowDefault, TEXT("GetJobsRules"), false) : nullptr;
		return Row ? *Row : Fallback;
	}

	const FBharatJobRow* FindJob(const UObject* WorldContext, FName JobId)
	{
		const UBharatContentSubsystem* Content = BharatGameplay::GetContent(WorldContext);
		const UDataTable* Table = Content ? Content->GetTable(BharatJobTables::Jobs) : nullptr;
		return Table && !JobId.IsNone() ? Table->FindRow<FBharatJobRow>(JobId, TEXT("FindJob"), false) : nullptr;
	}

	bharat::rules::FJobRequirements ToRequirements(const FBharatJobRow& Row)
	{
		bharat::rules::FJobRequirements Out;
		Out.UnlockLevel = Row.UnlockLevel;
		Out.Licence = TCHAR_TO_UTF8(*Row.RequiresLicence);
		Out.Permit = TCHAR_TO_UTF8(*Row.RequiresPermit);
		Out.bApplication = Row.bRequiresApplication;
		Out.Faction = TCHAR_TO_UTF8(*Row.RequiresFaction);
		Out.bHasStreetRepMin = Row.RequiresStreetRepMin != MIN_int32;
		Out.StreetRepMin = Out.bHasStreetRepMin ? Row.RequiresStreetRepMin : 0;
		Out.bHasCivicRepMin = Row.RequiresCivicRepMin != MIN_int32;
		Out.CivicRepMin = Out.bHasCivicRepMin ? Row.RequiresCivicRepMin : 0;
		return Out;
	}

	bharat::rules::FMeterTariff ToTariff(const FBharatJobRow& Row)
	{
		bharat::rules::FMeterTariff Out;
		Out.BaseFare = Row.TaskMeterBaseFare;
		Out.BaseKm = Row.TaskMeterBaseKm;
		Out.PerKm = Row.TaskMeterPerKm;
		Out.DistanceMultiplier = Row.TaskMeterDistanceMultiplier;
		Out.NightSurchargePercent = Row.TaskMeterNightSurchargePercent;
		if (Row.TaskMeterNightHoursIst.Num() == 2)
		{
			Out.NightStartHourIst = Row.TaskMeterNightHoursIst[0];
			Out.NightEndHourIst = Row.TaskMeterNightHoursIst[1];
		}
		return Out;
	}

	const TArray<FName>& RepairKinds()
	{
		static const TArray<FName> Kinds = {TEXT("puncture"), TEXT("battery"), TEXT("body_panel"), TEXT("engine"), TEXT("radiator"), TEXT("full_service"), TEXT("tune")};
		return Kinds;
	}

	int32 RepairBasePay(const FBharatJobRow& Row, FName RepairKind)
	{
		const int32 Pay[] = {Row.TaskPayByRepairPuncture, Row.TaskPayByRepairBattery, Row.TaskPayByRepairBodyPanel, Row.TaskPayByRepairEngine,
			Row.TaskPayByRepairRadiator, Row.TaskPayByRepairFullService, Row.TaskPayByRepairTune};
		const int32 Index = RepairKinds().IndexOfByKey(RepairKind);
		return Index == INDEX_NONE ? 0 : Pay[Index];
	}

	FText GateText(bharat::rules::EJobGate Gate, const FBharatJobRow& Row)
	{
		using bharat::rules::EJobGate;
		switch (Gate)
		{
		case EJobGate::LevelTooLow: return FText::Format(LOCTEXT("GateLevel", "You need level {0}."), Row.UnlockLevel);
		case EJobGate::MissingLicence: return LOCTEXT("GateLicence", "You need the right driving licence. Visit the RTO.");
		case EJobGate::LicenceSuspended: return LOCTEXT("GateSuspended", "Your driving licence is suspended.");
		case EJobGate::MissingPermit: return LOCTEXT("GatePermit", "You need a vendor permit from the ward office.");
		case EJobGate::StreetRepTooLow: return FText::Format(LOCTEXT("GateStreet", "You need Street reputation {0}."), Row.RequiresStreetRepMin);
		case EJobGate::CivicRepTooLow: return FText::Format(LOCTEXT("GateCivic", "You need Civic reputation {0}."), Row.RequiresCivicRepMin);
		case EJobGate::NeedsApplication: return LOCTEXT("GateFaction", "You must apply and be accepted first.");
		default: return FText::GetEmpty();
		}
	}

	int32 UnitPrice(double StreetPrice, double Percent, const FBharatJobRow& Row)
	{
		// Same bounds as saleBounds in Server/nakama/src/domain/jobs.ts, so a legal percent never rounds out of range.
		const int32 Low = FMath::CeilToInt32(StreetPrice * Row.TaskMinPricePercent / 100.0);
		const int32 High = FMath::FloorToInt32(StreetPrice * (100.0 + Row.TaskMaxMarkupPercent) / 100.0);
		return FMath::Max(1, FMath::Clamp(FMath::RoundToInt32(StreetPrice * Percent / 100.0), Low, FMath::Max(Low, High)));
	}
}

#undef LOCTEXT_NAMESPACE
