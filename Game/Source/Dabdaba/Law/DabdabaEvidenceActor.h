// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Economy/DabdabaInteractable.h"
#include "GameFramework/Actor.h"

#include "DabdabaEvidenceActor.generated.h"

class USphereComponent;
class UStaticMeshComponent;

/**
 * A shell casing on the ground. Everyone sees it (it is a clue players can notice); only on-duty police can collect
 * it, which matches it to the shooter's open case. It disappears when its retention (wanted.json) runs out.
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaEvidenceActor : public AActor, public IDabdabaInteractable
{
	GENERATED_BODY()

public:
	ADabdabaEvidenceActor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: fills in who fired it and starts the retention clock. */
	void InitCasing(const FString& InShooterCharacterId, FName InWeaponRowId, int64 InCreatedUnix, float RetentionSeconds);

	const FString& GetShooterCharacterId() const { return ShooterCharacterId; }
	int64 GetCreatedUnix() const { return CreatedUnix; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Evidence")
	FName GetWeaponRowId() const { return WeaponRowId; }

	// IDabdabaInteractable
	virtual FText GetInteractionLabel(APawn* User) const override;
	virtual bool CanInteract(APawn* User) const override;
	virtual void Interact(APawn* User) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Evidence")
	TObjectPtr<USphereComponent> InteractionSphere;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Evidence")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Calibre is visible to anyone who looks; the shooter's identity is not. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Evidence")
	FName WeaponRowId;

private:
	FString ShooterCharacterId;
	int64 CreatedUnix = 0;
};
