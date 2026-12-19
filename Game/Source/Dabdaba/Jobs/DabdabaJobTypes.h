// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Rules/JobsRules.h"

#include "DabdabaJobTypes.generated.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaJobs, Log, All);

namespace DabdabaJobTables
{
	inline const FName Jobs(TEXT("Jobs"));
	/** Single-row table from the root of jobs.json (Shared-file request in docs/manual/WS-F.md). */
	inline const FName JobsRules(TEXT("JobsRules"));
	inline const FName RowDefault(TEXT("default"));
}

/** Row names of the version-1 jobs. */
namespace DabdabaJobIds
{
	inline const FName AutoDriver(TEXT("auto_driver"));
	inline const FName Delivery(TEXT("delivery_rider"));
	inline const FName Vendor(TEXT("street_vendor"));
	inline const FName Mechanic(TEXT("mechanic"));
	inline const FName Police(TEXT("police_constable"));
	inline const FName Courier(TEXT("street_courier"));
	inline const FName Guide(TEXT("tour_guide"));
}

/** jobs.json "jobs". Pay columns are for the UI; Nakama computes every payment from the same source. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaJobRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") int32 UnlockLevel = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") FString RequiresLicence;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") bool bRequiresApplication = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") FString RequiresPermit;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") FString RequiresFaction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") bool bRequiresGuideLicence = false;
	/** The columns are missing when the source is null; this value means "no minimum". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") int32 RequiresCivicRepMin = MIN_int32;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") int32 RequiresStreetRepMin = MIN_int32;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") TArray<int32> PayBand;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") int32 MaxPayPerMinute = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") float TaskCooldownS = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") FString TaskType;

	// Fares
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fare") float TaskMeterBaseFare = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fare") float TaskMeterBaseKm = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fare") float TaskMeterPerKm = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fare") float TaskMeterDistanceMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fare") float TaskMeterNightSurchargePercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fare") TArray<int32> TaskMeterNightHoursIst;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fare") TArray<int32> TaskBargainRangePercent;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fare") float TaskTipMaxPercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fare") float TaskTipRulesFastBonusPercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fare") float TaskTipRulesNoCrashBonusPercent = 0.f;

	// Trips
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trip") float TaskMaxPlausibleSpeedKmh = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trip") float TaskMinDistanceM = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trip") int32 TaskBasePay = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trip") float TaskPerKm = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trip") float TaskDistanceMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trip") float TaskOnTimeBonusPercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trip") float TaskLatePenaltyPercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trip") float TaskRainMultiplier = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trip") float TaskTimerSecondsPerKm = 0.f;

	// Vendor
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vendor") TArray<FString> TaskSellable;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vendor") float TaskMaxMarkupPercent = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vendor") float TaskMinPricePercent = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Vendor") int32 TaskMaxSalesPerMinute = 0;

	// Mechanic
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanic") int32 TaskPayByRepairPuncture = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanic") int32 TaskPayByRepairBattery = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanic") int32 TaskPayByRepairBodyPanel = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanic") int32 TaskPayByRepairEngine = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanic") int32 TaskPayByRepairRadiator = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanic") int32 TaskPayByRepairFullService = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanic") int32 TaskPayByRepairTune = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanic") float TaskMinigameScoreBonusPercentMax = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mechanic") int32 TaskPlayerCustomerTipMax = 0;

	// Police
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Police") int32 TaskSalaryPerShift = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Police") int32 TaskBonusesChallanIssued = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Police") int32 TaskBonusesArrest = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Police") int32 TaskBonusesArrestWithWarrant = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Police") int32 TaskBonusesEvidenceLogged = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Police") int32 TaskBonusesCaseClosed = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Police") int32 TaskMaxBonusPerShift = 0;

	// Courier
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Courier") float TaskHeatBonusPercentPerFirLevel = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Courier") int32 TaskFirOnCaught = 0;

	// Tour guide
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tour") int32 TaskPerStop = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tour") int32 TaskPerNpcVisitor = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tour") int32 TaskPerPlayerVisitor = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tour") int32 TaskMaxVisitors = 8;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tour") int32 TaskMinStops = 3;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tour") int32 TaskMaxStops = 8;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tour") float TaskMinStopSeconds = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") int32 XpPerTask = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") FString Skill;
	/** Vehicles row the job is done with; empty when any (or none) will do. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") FString Vehicle;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") FString ClipMoment;
};

/** jobs.json "shift" as one row named "default"; the defaults equal the source file. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaJobsRulesRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") int32 ShiftNominalMinutes = 20;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Jobs") int32 ShiftMinMinutesForSalary = 15;
};

/** Where a job's current task stands, for the HUD and the map marker. */
UENUM(BlueprintType)
enum class EDabdabaJobStage : uint8
{
	Idle,
	ToPickup,
	/** A passenger is waiting for the driver to choose meter or a bargained fare. */
	Offer,
	ToDropoff,
	/** Vendor: the cart is open. */
	Selling,
	/** Mechanic: waiting for the player customer to agree. */
	AwaitingApproval,
	Minigame,
	OnDuty,
	/** Guide: walking a group from stop to stop. */
	Touring
};

/** Replicated to the worker only. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaJobTaskState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Jobs") EDabdabaJobStage Stage = EDabdabaJobStage::Idle;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") FText Instruction;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") FVector Target = FVector::ZeroVector;
	/** Server Unix second a timed delivery should arrive by; 0 without a timer. */
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") int64 DeadlineUnix = 0;
	/** Distance driven on this task so far, for the meter display. */
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") float DistanceM = 0.f;
	/** Vendor: customers waiting. */
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") int32 QueueLength = 0;
	/** Mechanic: server times (GameState clock) at which the player must tap. */
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") TArray<double> MinigameSteps;
};

/** What the backend paid for one task. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaJobPayment
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Jobs") FName JobId;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") bool bOk = false;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") FString Reason;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") int64 Pay = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") int64 Tip = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") int32 Xp = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") bool bCapped = false;
};

/** Things the worker's client can ask its job to do. */
UENUM(BlueprintType)
enum class EDabdabaJobAction : uint8
{
	/** Ask for the next fare, delivery or package. */
	RequestTask,
	/** Auto driver: take the passenger on the meter. */
	AcceptMeter,
	/** Auto driver: name a price; Value is percent over or under the meter. */
	AcceptBargain,
	/** Drop the current task without pay. */
	AbandonTask,
	/** Vendor: set up the cart where the player stands. */
	PlaceCart,
	/** Vendor: set the price of Arg to Value percent of the street price. */
	SetPrice,
	/** Vendor: serve the next customer in the queue. */
	ServeCustomer,
	/** Mechanic: start repair kind Arg on vehicle Target (or at a repair bay when Target is a job point). */
	StartRepair,
	/** Mechanic: a tap at server time Value. */
	MinigameTap
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaJobActionRequest
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Jobs") EDabdabaJobAction Action = EDabdabaJobAction::RequestTask;
	UPROPERTY(BlueprintReadWrite, Category = "Jobs") TObjectPtr<AActor> Target;
	UPROPERTY(BlueprintReadWrite, Category = "Jobs") FName Arg;
	UPROPERTY(BlueprintReadWrite, Category = "Jobs") double Value = 0.0;
};

namespace DabdabaJobs
{
	DABDABA_API const FDabdabaJobsRulesRow& GetJobsRules(const UObject* WorldContext);
	DABDABA_API const FDabdabaJobRow* FindJob(const UObject* WorldContext, FName JobId);
	DABDABA_API dabdaba::rules::FJobRequirements ToRequirements(const FDabdabaJobRow& Row);
	DABDABA_API dabdaba::rules::FMeterTariff ToTariff(const FDabdabaJobRow& Row);
	/** Base pay of a repair kind, or 0 when the job does not know it. Display and validation only. */
	DABDABA_API int32 RepairBasePay(const FDabdabaJobRow& Row, FName RepairKind);
	DABDABA_API const TArray<FName>& RepairKinds();
	DABDABA_API FText GateText(dabdaba::rules::EJobGate Gate, const FDabdabaJobRow& Row);
	/** Unit price the server reports for a percent of the street price, inside the backend's rounding bounds. */
	DABDABA_API int32 UnitPrice(double StreetPrice, double Percent, const FDabdabaJobRow& Row);
}
