// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "BharatCrimeComponent.generated.h"

class ABharatShopActor;

/** A heist as its crew sees it. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatHeistView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Heist") FName HeistId;
	UPROPERTY(BlueprintReadOnly, Category = "Heist") FString Stage;
	UPROPERTY(BlueprintReadOnly, Category = "Heist") bool bRunning = false;
	UPROPERTY(BlueprintReadOnly, Category = "Heist") bool bPoliceAlerted = false;
	UPROPERTY(BlueprintReadOnly, Category = "Heist") bool bIsLeader = false;
	/** 0..1 of the hold timer in the current stage. */
	UPROPERTY(BlueprintReadOnly, Category = "Heist") float StageProgress = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Heist") TArray<FText> CrewNames;
	/** Last refusal or result, for the planning board. */
	UPROPERTY(BlueprintReadOnly, Category = "Heist") FText Message;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatHeistViewChanged, const FBharatHeistView&, View);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatHeistInvite, const FText&, LeaderName, FName, HeistId);

/** Robbery and heist requests from a player, and the crew's view of their heist. The subsystems make every decision. */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatCrimeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatCrimeComponent();

	static UBharatCrimeComponent* Get(const AActor* Character);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Crime") void ServerRobShop(ABharatShopActor* Shop);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Crime") void ServerPlanHeist(FName HeistId);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Crime") void ServerInviteToCrew(APawn* Player);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Crime") void ServerAnswerInvite(bool bAccept);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Crime") void ServerStartHeist();
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Bharat|Crime") void ServerLeaveCrew();

	UFUNCTION(Client, Reliable) void ClientHeistInvite(const FText& LeaderName, FName HeistId);

	UFUNCTION(BlueprintPure, Category = "Bharat|Crime") const FBharatHeistView& GetHeistView() const { return HeistView; }

	/** Server: the heist subsystem publishes state here. */
	void SetHeistView(const FBharatHeistView& View);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Crime") FBharatHeistViewChanged OnHeistViewChanged;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Crime") FBharatHeistInvite OnHeistInvite;

protected:
	UFUNCTION() void OnRep_HeistView();

	UPROPERTY(ReplicatedUsing = OnRep_HeistView) FBharatHeistView HeistView;
};
