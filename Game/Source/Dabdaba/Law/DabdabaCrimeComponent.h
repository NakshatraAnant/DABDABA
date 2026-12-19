// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "DabdabaCrimeComponent.generated.h"

class ADabdabaShopActor;

/** A heist as its crew sees it. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaHeistView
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

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaHeistViewChanged, const FDabdabaHeistView&, View);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaHeistInvite, const FText&, LeaderName, FName, HeistId);

/** Robbery and heist requests from a player, and the crew's view of their heist. The subsystems make every decision. */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaCrimeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaCrimeComponent();

	static UDabdabaCrimeComponent* Get(const AActor* Character);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Crime") void ServerRobShop(ADabdabaShopActor* Shop);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Crime") void ServerPlanHeist(FName HeistId);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Crime") void ServerInviteToCrew(APawn* Player);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Crime") void ServerAnswerInvite(bool bAccept);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Crime") void ServerStartHeist();
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Crime") void ServerLeaveCrew();

	UFUNCTION(Client, Reliable) void ClientHeistInvite(const FText& LeaderName, FName HeistId);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Crime") const FDabdabaHeistView& GetHeistView() const { return HeistView; }

	/** Server: the heist subsystem publishes state here. */
	void SetHeistView(const FDabdabaHeistView& View);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Crime") FDabdabaHeistViewChanged OnHeistViewChanged;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Crime") FDabdabaHeistInvite OnHeistInvite;

protected:
	UFUNCTION() void OnRep_HeistView();

	UPROPERTY(ReplicatedUsing = OnRep_HeistView) FDabdabaHeistView HeistView;
};
