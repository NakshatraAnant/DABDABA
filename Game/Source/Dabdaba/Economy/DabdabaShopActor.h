// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Economy/DabdabaInteractable.h"
#include "GameFramework/Actor.h"

#include "DabdabaShopActor.generated.h"

class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaRobberyChanged, APawn*, Robber, bool, bActive);

/**
 * A shop counter. The context button says "Buy" and opens the shop screen, or "Rob" when the player holds a firearm at a
 * robbable shop outside safe zones. A robbery runs on the server: stay armed inside until the till is empty.
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaShopActor : public AActor, public IDabdabaInteractable
{
	GENERATED_BODY()

public:
	ADabdabaShopActor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;

	virtual FText GetInteractionLabel(APawn* User) const override;
	virtual bool CanInteract(APawn* User) const override;
	virtual void Interact(APawn* User) override;

	/** Server: starts a robbery after every check. False with a player-facing reason when refused. */
	bool TryStartRobbery(APawn* Robber, FText& OutReason);

	/** Server unix second when the till will be empty; 0 when nobody is robbing. For the HUD and the shopkeeper's animation. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Shop") int64 GetRobberyEndsUnix() const { return RobberyEndsUnix; }

	/** Shops row. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dabdaba|Shop")
	FName ShopId;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Shop") FDabdabaRobberyChanged OnRobberyChanged;

protected:
	bool WantsToRob(const APawn* User) const;
	void StopRobbery(bool bCompleted);

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Shop") TObjectPtr<UStaticMeshComponent> Counter;
	UPROPERTY(Replicated) int64 RobberyEndsUnix = 0;

private:
	TWeakObjectPtr<APawn> CurrentRobber;
	double SecondsLeft = 0.0;
	int64 LastRobbedUnix = 0;
};
