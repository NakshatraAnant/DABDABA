// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"

#include "BharatGameInstance.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatConnectionProblem, bool, bIsTravelFailure, const FString&, Reason);

/**
 * Game instance. Systems live in subsystems (content, backend, platform, voice...); this class only turns engine
 * network and travel failures into one event the UI can show, so a dropped 4G connection is explained to the player.
 */
UCLASS()
class BHARAT_API UBharatGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Connection")
	FBharatConnectionProblem OnConnectionProblem;

	/** Last problem text, so a screen opened after the failure can still show it. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Connection")
	const FString& GetLastConnectionProblem() const { return LastConnectionProblem; }

private:
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);

	FString LastConnectionProblem;
	FDelegateHandle NetworkFailureHandle;
	FDelegateHandle TravelFailureHandle;
};
