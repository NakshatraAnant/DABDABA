// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Jobs/BharatJobTypes.h"
#include "UObject/Object.h"

#include "BharatJobBase.generated.h"

class ABharatCharacter;
class UBharatJobComponent;
class UBharatJobSubsystem;

/** Measures one trip on the server: distance actually travelled, time, top speed and crashes. */
struct BHARAT_API FBharatTripMeter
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
 * sends an amount of money. Owned by the worker's UBharatJobComponent and ticked by it a few times a second.
 */
UCLASS(Abstract)
class BHARAT_API UBharatJobBase : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override;

	/** Called once when the shift starts and once when it ends (also on disconnect). */
	virtual void BeginShift();
	virtual void EndShift();
	virtual void TickJob(float DeltaSeconds);

	/** A validated request from the worker's client. */
	virtual void HandleAction(const FBharatJobActionRequest& Request);

	UBharatJobComponent* GetComponent() const;
	ABharatCharacter* GetWorker() const;
	UBharatJobSubsystem* GetJobs() const;

protected:
	const FBharatJobRow& Row() const;
	/** Publishes the HUD state. */
	void SetState(const FBharatJobTaskState& State);
	FBharatJobTaskState& EditState();
	void Tell(const FText& Message) const;
	/** Sends the facts; the cooldown starts now. */
	void Report(const TSharedRef<FJsonObject>& Facts);
	virtual void OnReported(const FBharatJobPayment& Payment);

	double NowS() const;
	bool IsCoolingDown() const;
	/** Location that travels: the vehicle while driving, else the body. */
	FVector GetTravelLocation() const;
	bool HasArrived(const FVector& Target) const;
	bool IsStopped() const;
	/** Checks the measured trip with the same limits Nakama uses, so an impossible trip is refused before it is sent. */
	bool CheckTrip(const FBharatTripMeter& Trip);

	UPROPERTY()
	FBharatJobRow CachedRow;

	double LastReportS = -1.0e9;
	double ShiftStartS = 0.0;
};
