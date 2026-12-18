// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/BharatJobBase.h"

#include "BharatDeliveryJob.generated.h"

class ABharatJobPoint;

/** Delivery rider: collect an order, race the timer. Reports distance, time and whether it rained. */
UCLASS()
class BHARAT_API UBharatDeliveryJob : public UBharatJobBase
{
	GENERATED_BODY()

public:
	virtual void TickJob(float DeltaSeconds) override;
	virtual void HandleAction(const FBharatJobActionRequest& Request) override;

private:
	bool IsRidingTwoWheeler() const;
	void FindOrder();
	void Reset();

	UPROPERTY() TObjectPtr<ABharatJobPoint> Pickup;
	UPROPERTY() TObjectPtr<ABharatJobPoint> Drop;
	FBharatTripMeter Trip;
	/** Rain at any moment of the ride counts: a shower that just ended still soaked the rider. */
	bool bRained = false;
};
