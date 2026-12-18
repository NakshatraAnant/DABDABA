// Copyright Bharat project. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"

#include "BharatPlayerController.generated.h"

class ABharatCharacter;

/** Modular receiver: phone, chat, voice and UI attach their components here (CONTRACTS section 6). */
UCLASS()
class BHARAT_API ABharatPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void PreInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PawnLeavingGame() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void ClientWasKicked_Implementation(const FText& KickReason) override;

	/** The player's body, also while they are driving a vehicle. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Player")
	ABharatCharacter* GetBharatCharacter() const;

	/** Server: the body spawned for this player. */
	void SetBharatCharacter(ABharatCharacter* InCharacter);

	/** Why the server ended the connection, for the main menu. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Player")
	FText GetLastKickReason() const { return LastKickReason; }

private:
	UPROPERTY(Replicated)
	TObjectPtr<ABharatCharacter> OwnedCharacter;

	FText LastKickReason;
};
