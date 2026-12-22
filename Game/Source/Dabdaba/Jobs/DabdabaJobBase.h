// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Jobs/DabdabaJobTypes.h"
#include "UObject/Object.h"

#include "DabdabaJobBase.generated.h"

class ADabdabaCharacter;
class UDabdabaJobComponent;
class UDabdabaJobSubsystem;

/** Measures one trip on the server: distance actually travelled, time, top speed and crashes. */
struct DABDABA_API FDabdabaTripMeter
{
	void Start(const FVector& Location, double NowS);
	/** One sample. SpeedLimitKmh is the job's plausible speed: faster jumps are teleports and add no distance. */
	void Sample(const FVector& Location, double NowS, double SpeedLimitKmh, double CrashDropKmh);

	double DurationS(double NowS) const { return FMath::Max(0.0, NowS - StartS); }
	double StraightLineM(const FVector& Location) const { return FVector::Dist(StartLocation, Location) / 100.0; }

	double DistanceM = 0.0;
	double MaxSpeedKmh = 0.0;
	bool bCrashed = false;
	bool bRunning = false;

private:
	FVector StartLocation = FVector::ZeroVector;
	FVector LastLocation = FVector::ZeroVector;
	double StartS = 0.0;
	double LastS = 0.0;
	double LastSpeedKmh = 0.0;
};

/**
 * One shift of one job on the server. Subclasses run the task loop and report measured facts; none of them knows or
 * sends an amount of money. Owned by the worker's UDabdabaJobComponent and ticked by it a few times a second.
 */
UCLASS(Abstract)
class DABDABA_API UDabdabaJobBase : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override;

	/** Called once when the shift starts and once when it ends (also on disconnect). */
	virtual void BeginShift();
	virtual void EndShift();
	virtual void TickJob(float DeltaSeconds);

	/** A validated request from the worker's client. */
	virtual void HandleAction(const FDabdabaJobActionRequest& Request);

	UDabdabaJobComponent* GetComponent() const;
	ADabdabaCharacter* GetWorker() const;
	UDabdabaJobSubsystem* GetJobs() const;

	/** Plays a clip of data/tables/animations.json on the worker, if the animation rules allow it now. Looks only. */
	void PlayAnimation(FName ClipId) const;

protected:
	const FDabdabaJobRow& Row() const;
	/** Publishes the HUD state. */
	void SetState(const FDabdabaJobTaskState& State);
	FDabdabaJobTaskState& EditState();
	void Tell(const FText& Message) const;
	/** Sends the facts; the cooldown starts now. */
	void Report(const TSharedRef<FJsonObject>& Facts);
	virtual void OnReported(const FDabdabaJobPayment& Payment);

	double NowS() const;
	bool IsCoolingDown() const;
	/** Location that travels: the vehicle while driving, else the body. */
	FVector GetTravelLocation() const;
	bool HasArrived(const FVector& Target) const;
	bool IsStopped() const;
	/** Checks the measured trip with the same limits Nakama uses, so an impossible trip is refused before it is sent. */
	bool CheckTrip(const FDabdabaTripMeter& Trip);

	UPROPERTY()
	FDabdabaJobRow CachedRow;

	double LastReportS = -1.0e9;
	double ShiftStartS = 0.0;
};
