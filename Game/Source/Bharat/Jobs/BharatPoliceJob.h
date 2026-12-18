// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/BharatJobBase.h"

#include "BharatPoliceJob.generated.h"

/** Police constable: a shift of duty. The salary needs 15 minutes; bonuses come from real police work (ReportPoliceBonus). */
UCLASS()
class BHARAT_API UBharatPoliceJob : public UBharatJobBase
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
