// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/DabdabaJobBase.h"

#include "DabdabaAutoDriverJob.generated.h"

class ADabdabaJobPoint;

/**
 * Auto-rickshaw driver: pick up an NPC at a stand or take a player passenger, agree on the meter or a bargained fare,
 * drive there. Reports distance, time, fare mode, the agreed percent, whether the trip was quick and whether it crashed.
 */
UCLASS()
class DABDABA_API UDabdabaAutoDriverJob : public UDabdabaJobBase
{
	GENERATED_BODY()

public:
	virtual void TickJob(float DeltaSeconds) override;
	virtual void HandleAction(const FDabdabaJobActionRequest& Request) override;

	/** A player passenger in this driver's auto named a destination. */
	bool OfferPlayerFare(ADabdabaCharacter* Passenger, const FVector& Destination);

	/** The most an NPC accepts above (or wants below) the meter, rolled per passenger inside the job's bargain range. */
	static double RollNpcLimitPercent(const FDabdabaJobRow& InRow, FRandomStream& Stream);

private:
	bool IsDrivingJobVehicle() const;
	void FindPassenger();
	void Accept(bool bBargain, double Percent);
	void Complete();
	void Reset();

	UPROPERTY() TObjectPtr<ADabdabaJobPoint> Pickup;
	UPROPERTY() TObjectPtr<ADabdabaJobPoint> Dropoff;
	TWeakObjectPtr<ADabdabaCharacter> PlayerPassenger;
	FVector Destination = FVector::ZeroVector;
	FDabdabaTripMeter Trip;
	double NpcLimitPercent = 0.0;
	double AgreedPercent = 0.0;
	double OfferS = 0.0;
	bool bBargained = false;
};
