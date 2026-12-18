// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/BharatJobBase.h"

#include "BharatMechanicJob.generated.h"

/**
 * Mechanic: repair kinds from jobs.json with a timing mini-game. The server plans the beats and scores the taps; a
 * player customer must agree to the repair (and chooses the tip) before work starts.
 */
UCLASS()
class BHARAT_API UBharatMechanicJob : public UBharatJobBase
{
	GENERATED_BODY()

public:
	virtual void TickJob(float DeltaSeconds) override;
	virtual void HandleAction(const FBharatJobActionRequest& Request) override;

	/** The vehicle's owner or driver agrees. Their tip moves from their own wallet, so only they can set it. */
	bool ApproveByCustomer(ABharatCharacter* Customer, int32 Tip);

	/** Score 0..100 for taps against planned beats; each beat takes the nearest unused tap. */
	static double ScoreTaps(const TArray<double>& Beats, const TArray<double>& Taps, double WindowS);

private:
	void Propose(AActor* Target, FName Kind);
	void StartMinigame();
	void Finish();
	void Reset();
	bool IsNearTarget() const;

	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<ABharatCharacter> Customer;
	FName RepairKind;
	TArray<double> Taps;
	int32 CustomerTip = 0;
	double WorkStartS = 0.0;
	double ProposedS = 0.0;
};
