// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/DabdabaJobBase.h"

#include "DabdabaCourierJob.generated.h"

class ADabdabaJobPoint;

/**
 * Courier for the street: carry a sealed package across the city. The more wanted the courier, the better the pay;
 * a search by the police ends the run with an FIR. The package is never opened and its contents are never named.
 */
UCLASS()
class DABDABA_API UDabdabaCourierJob : public UDabdabaJobBase
{
	GENERATED_BODY()

public:
	virtual void TickJob(float DeltaSeconds) override;
	virtual void HandleAction(const FDabdabaJobActionRequest& Request) override;

	bool IsCarryingPackage() const { return Trip.bRunning; }

	/** Police found the package. Reports the crime and the lost run; false when there was nothing to find. */
	bool HandleCaught(APawn* Officer);

private:
	void Reset();
	TSharedRef<FJsonObject> BuildFacts(bool bCaught) const;

	UPROPERTY() TObjectPtr<ADabdabaJobPoint> Pickup;
	UPROPERTY() TObjectPtr<ADabdabaJobPoint> Drop;
	FDabdabaTripMeter Trip;
	/** Highest FIR level during the run: losing the police before the drop does not undo the risk. */
	int32 HighestFir = 0;
};
