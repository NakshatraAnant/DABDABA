// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaServerTravelSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaTravelFailed, const FText&, Reason);

/** Moves this client between the city server and on-demand history sessions, and remembers the way back. */
UCLASS()
class DABDABA_API UDabdabaServerTravelSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Joins a city as CharacterId. An empty Address uses the default city from the project settings. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Travel")
	void JoinCity(const FString& Address, const FString& CharacterId);

	/** Joins a history session with a one-time ticket. ReturnTransform is where the player stood in the city. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Travel")
	void TravelToSession(const FString& Host, int32 Port, const FString& Ticket, const FTransform& ReturnTransform);

	/** Back to the city joined last, at the spot the character left from. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Travel")
	void ReturnToCity();

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Travel")
	bool IsInHistorySession() const { return bInHistorySession; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Travel")
	const FTransform& GetReturnTransform() const { return ReturnTransform; }

	/** Join URLs. Empty when a part is not safe to put in a URL (it could otherwise add options of its own). */
	static FString MakeCityUrl(const FString& Address, const FString& Token, const FString& CharacterId, bool bReturning);
	static FString MakeSessionUrl(const FString& Host, int32 Port, const FString& Ticket);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Travel")
	FDabdabaTravelFailed OnTravelFailed;

private:
	void JoinCityWithFreshToken(bool bReturning);
	void Travel(const FString& Url);
	void HandleNetworkFailure(UWorld* World, class UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);

	FString CityAddress;
	FString CityCharacterId;
	FTransform ReturnTransform = FTransform::Identity;
	bool bInHistorySession = false;
	FDelegateHandle NetworkFailureHandle;
	FDelegateHandle TravelFailureHandle;
};
