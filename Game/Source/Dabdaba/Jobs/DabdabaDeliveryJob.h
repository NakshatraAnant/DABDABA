// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/DabdabaJobBase.h"

#include "DabdabaDeliveryJob.generated.h"

class ADabdabaJobPoint;

/** Delivery rider: collect an order, race the timer. Reports distance, time and whether it rained. */
UCLASS()
class DABDABA_API UDabdabaDeliveryJob : public UDabdabaJobBase
{
	GENERATED_BODY()

public:
	virtual void TickJob(float DeltaSeconds) override;
	virtual void HandleAction(const FDabdabaJobActionRequest& Request) override;

private:
	bool IsRidingTwoWheeler() const;
	void FindOrder();
	void Reset();

	UPROPERTY() TObjectPtr<ADabdabaJobPoint> Pickup;
	UPROPERTY() TObjectPtr<ADabdabaJobPoint> Drop;
	FDabdabaTripMeter Trip;
	/** Rain at any moment of the ride counts: a shower that just ended still soaked the rider. */
	bool bRained = false;
};
