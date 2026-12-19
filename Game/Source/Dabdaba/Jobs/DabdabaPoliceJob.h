// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/DabdabaJobBase.h"

#include "DabdabaPoliceJob.generated.h"

/** Police constable: a shift of duty. The salary needs 15 minutes; bonuses come from real police work (ReportPoliceBonus). */
UCLASS()
class DABDABA_API UDabdabaPoliceJob : public UDabdabaJobBase
{
	GENERATED_BODY()

public:
	virtual void BeginShift() override;
	virtual void EndShift() override;
	virtual void TickJob(float DeltaSeconds) override;

private:
	void SetDuty(bool bOnDuty) const;

	bool bSalaryReady = false;
};
