// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Rules/EvidenceRules.h"
#include "Rules/HeistRules.h"
#include "Rules/WantedRules.h"

#include "DabdabaLawTypes.generated.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaLaw, Log, All);

/** Content table ids owned by Law (docs/dev/CONTRACTS.md section 2). */
namespace DabdabaLawTables
{
	inline const FName FirLevels(TEXT("FirLevels"));
	inline const FName Crimes(TEXT("Crimes"));
	inline const FName Heists(TEXT("Heists"));
	/** Single-row table built from the root of wanted.json (Shared-file request in docs/manual/WS-F.md). */
	inline const FName LawRules(TEXT("LawRules"));
	inline const FName RowDefault(TEXT("default"));
}

/** wanted.json "levels". The row name is the level number. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaFirLevelRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") int32 Level = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") TArray<FString> Examples;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") FString Response;
	/** Real seconds out of sight to clear. Missing (null in the source) means it never clears. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float ClearOutOfSightS = -1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") int32 NpcUnits = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") bool bNotifyPlayerPolice = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") bool bRoadblocks = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") int32 SpecialUnitMinRank = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") bool bServerWideAlert = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") FString BailItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") int32 JailMinutes = 0;
};

/** wanted.json "crimes". */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCrimeRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") int32 FirLevel = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") int32 StreetRep = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") int32 CivicRep = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") bool bFlagsModerationReviewIfNoRpContext = false;
};

/** shops.json "heists". */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHeistRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") FString Zone;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") int32 CrewMin = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") int32 CrewMax = 6;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") TArray<FString> Stages;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") FString PoliceAlertStage;
	/** Shown to the crew as the expected haul; the backend decides the payout. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") TArray<int32> LootCash;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") FString LootSplit;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") float CooldownGameDays = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") bool bServerWideCooldown = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") int32 FirLevel = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") int32 MinPoliceOnline = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Heist") int32 MinCrewLevel = 10;
};

/**
 * Root-level numbers of wanted.json (escalation, evidence, random killing) as one row named "default". The defaults
 * below equal the source file so the game still follows the design if the table has not been generated yet.
 */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaLawRulesRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") int32 MaxFirLevelDefault = 4;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") int32 EscalationRepeatLevel4CountForLevel5 = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") float EscalationWindowGameDays = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") float EvidenceCctvClipSeconds = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") float EvidenceCctvRetentionGameDays = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") float EvidenceFingerprintRetentionGameDays = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") float EvidenceCasingRetentionGameDays = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") float EvidenceWitnessNpcReportChancePercent = 60.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") float EvidenceWitnessNpcRadiusM = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") int32 EvidenceWarrantMinEvidencePoints = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") int32 EvidenceEvidencePointsCctvClip = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") int32 EvidenceEvidencePointsFingerprint = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") int32 EvidenceEvidencePointsCasingMatch = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") int32 EvidenceEvidencePointsNpcWitness = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence") int32 EvidenceEvidencePointsPlayerReport = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") TArray<FString> SafeZones;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") int32 RandomKillingStreetRepPenalty = -15;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Law") bool bRandomKillingAutoFlagModeration = true;
};

/** Safe-zone kinds from wanted.json "safe_zones". No weapons and no crime inside. */
UENUM(BlueprintType)
enum class EDabdabaSafeZoneKind : uint8
{
	SpawnStation,
	Hospital,
	PlaceOfWorship,
	JobCentre,
	PlayerHome
};

UENUM(BlueprintType)
enum class EDabdabaEvidenceKind : uint8
{
	CctvClip,
	Fingerprint,
	CasingMatch,
	NpcWitness,
	PlayerReport
};

/** One piece of evidence attached to a case. Server only; police see summaries. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaEvidenceRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Evidence") EDabdabaEvidenceKind Kind = EDabdabaEvidenceKind::CctvClip;
	/** Camera id, witness id, casing id, vehicle id or reporter character id. */
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FString SourceId;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") int64 CreatedUnix = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FVector Location = FVector::ZeroVector;
	/** For CCTV: the clip window end (start = CreatedUnix). */
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") int64 ClipEndUnix = 0;
};

/** An FIR case against one character (opened by a crime, closed by an arrest or expiry). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCase
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FString CaseId;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FString SuspectCharacterId;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FText SuspectPublicName;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FName CrimeId;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FVector Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") int64 CreatedUnix = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") TArray<FDabdabaEvidenceRecord> Evidence;
	/** Characters who were near enough to have seen it; only they can file a player report on it. */
	UPROPERTY() TArray<FString> PotentialWitnessIds;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FString WarrantId;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") bool bClosed = false;
};

/** What a police officer's case board shows. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCaseSummary
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FString CaseId;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FText SuspectPublicName;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FName CrimeId;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FVector Location = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") int32 EvidencePoints = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") int32 WarrantThreshold = 3;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") bool bHasWarrant = false;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") int64 CreatedUnix = 0;
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaWarrant
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FString WarrantId;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FString CaseId;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") FString SuspectCharacterId;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") int64 IssuedUnix = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Evidence") int64 ExpiresUnix = 0;
};

/** Everything a city server must remember about open cases across a restart (srv_cases_save). */
USTRUCT()
struct DABDABA_API FDabdabaCaseBook
{
	GENERATED_BODY()

	UPROPERTY() TArray<FDabdabaCase> Cases;
	UPROPERTY() TArray<FDabdabaWarrant> Warrants;
};

/** Conversions from content rows to the engine-free rules. */
namespace DabdabaLaw
{
	DABDABA_API const FDabdabaLawRulesRow& GetLawRules(const UObject* WorldContext);
	DABDABA_API dabdaba::rules::FFirLevelTable BuildFirTable(const UObject* WorldContext);
	DABDABA_API dabdaba::rules::FEscalationRules BuildEscalation(const UObject* WorldContext);
	DABDABA_API dabdaba::rules::FEvidencePoints BuildEvidencePoints(const FDabdabaLawRulesRow& Rules);
	DABDABA_API dabdaba::rules::FEvidenceRetention BuildEvidenceRetention(const FDabdabaLawRulesRow& Rules, double RealSecondsPerGameDay);
	DABDABA_API dabdaba::rules::FHeistRules ToHeistRules(const FDabdabaHeistRow& Row, double RealSecondsPerGameDay);
	DABDABA_API dabdaba::rules::EEvidenceKind ToRules(EDabdabaEvidenceKind Kind);
	DABDABA_API const FDabdabaCrimeRow* FindCrime(const UObject* WorldContext, FName CrimeId);
	DABDABA_API const FDabdabaHeistRow* FindHeist(const UObject* WorldContext, FName HeistId);

	/** FIR rows converted for the rules (exposed for automation tests). */
	DABDABA_API dabdaba::rules::FFirLevelTable ToFirTable(const TArray<const FDabdabaFirLevelRow*>& Rows);
}
