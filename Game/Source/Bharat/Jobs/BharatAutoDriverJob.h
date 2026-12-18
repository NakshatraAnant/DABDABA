// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/BharatJobBase.h"

#include "BharatAutoDriverJob.generated.h"

class ABharatJobPoint;

/**
 * Auto-rickshaw driver: pick up an NPC at a stand or take a player passenger, agree on the meter or a bargained fare,
 * drive there. Reports distance, time, fare mode, the agreed percent, whether the trip was quick and whether it crashed.
 */
UCLASS()
class BHARAT_API UBharatAutoDriverJob : public UBharatJobBase
{
	GENERATED_BODY()

public:
	virtual void TickJob(float DeltaSeconds) override;
	virtual void HandleAction(const FBharatJobActionRequest& Request) override;

	/** A player passenger in this driver's auto named a destination. */
	bool OfferPlayerFare(ABharatCharacter* Passenger, const FVector& Destination);

	/** The most an NPC accepts above (or wants below) the meter, rolled per passenger inside the job's bargain range. */
	static double RollNpcLimitPercent(const FBharatJobRow& InRow, FRandomStream& Stream);

private:
	bool IsDrivingJobVehicle() const;
	void FindPassenger();
	void Accept(bool bBargain, double Percent);
	void Complete();
	void Reset();

	UPROPERTY() TObjectPtr<ABharatJobPoint> Pickup;
	UPROPERTY() TObjectPtr<ABharatJobPoint> Dropoff;
	TWeakObjectPtr<ABharatCharacter> PlayerPassenger;
	FVector Destination = FVector::ZeroVector;
	FBharatTripMeter Trip;
	double NpcLimitPercent = 0.0;
	double AgreedPercent = 0.0;
	double OfferS = 0.0;
	bool bBargained = false;
};
