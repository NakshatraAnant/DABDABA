// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Economy/BharatInteractable.h"
#include "GameFramework/Actor.h"

#include "BharatEvidenceActor.generated.h"

class USphereComponent;
class UStaticMeshComponent;

/**
 * A shell casing on the ground. Everyone sees it (it is a clue players can notice); only on-duty police can collect
 * it, which matches it to the shooter's open case. It disappears when its retention (wanted.json) runs out.
 */
UCLASS(Blueprintable)
class BHARAT_API ABharatEvidenceActor : public AActor, public IBharatInteractable
{
	GENERATED_BODY()

public:
	ABharatEvidenceActor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: fills in who fired it and starts the retention clock. */
	void InitCasing(const FString& InShooterCharacterId, FName InWeaponRowId, int64 InCreatedUnix, float RetentionSeconds);

	const FString& GetShooterCharacterId() const { return ShooterCharacterId; }
	int64 GetCreatedUnix() const { return CreatedUnix; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Evidence")
	FName GetWeaponRowId() const { return WeaponRowId; }

	// IBharatInteractable
	virtual FText GetInteractionLabel(APawn* User) const override;
	virtual bool CanInteract(APawn* User) const override;
	virtual void Interact(APawn* User) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Bharat|Evidence")
	TObjectPtr<USphereComponent> InteractionSphere;

	UPROPERTY(VisibleAnywhere, Category = "Bharat|Evidence")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Calibre is visible to anyone who looks; the shooter's identity is not. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Bharat|Evidence")
	FName WeaponRowId;

private:
	FString ShooterCharacterId;
	int64 CreatedUnix = 0;
};
