// Copyright Bharat project. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"

#include "BharatGameState.generated.h"

/** Carries the server clock: every client shows the same game time (DECISIONS.md D-020). */
UCLASS()
class BHARAT_API ABharatGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ABharatGameState();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Net")
	int64 GetServerUnixSeconds() const { return ServerUnixSeconds; }

	/**
	 * Clock offset for a client: server time minus local time, plus half the round trip. Small changes are ignored so
	 * the HUD clock does not jitter by a second back and forth.
	 */
	static double ComputeClockOffset(int64 ServerUnix, double LocalUnix, double RoundTripSeconds, double CurrentOffset, bool bHasOffset);

protected:
	UFUNCTION()
	void OnRep_ServerUnixSeconds();

private:
	void UpdateServerClock();

	UPROPERTY(ReplicatedUsing = OnRep_ServerUnixSeconds)
	int64 ServerUnixSeconds = 0;

	FTimerHandle ClockTimer;
	bool bHasOffset = false;
};
