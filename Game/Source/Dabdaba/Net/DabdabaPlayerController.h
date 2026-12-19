// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"

#include "DabdabaPlayerController.generated.h"

class ADabdabaCharacter;

/** Modular receiver: phone, chat, voice and UI attach their components here (CONTRACTS section 6). */
UCLASS()
class DABDABA_API ADabdabaPlayerController : public APlayerController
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
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	ADabdabaCharacter* GetDabdabaCharacter() const;

	/** Server: the body spawned for this player. */
	void SetDabdabaCharacter(ADabdabaCharacter* InCharacter);

	/** Why the server ended the connection, for the main menu. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	FText GetLastKickReason() const { return LastKickReason; }

private:
	UPROPERTY(Replicated)
	TObjectPtr<ADabdabaCharacter> OwnedCharacter;

	FText LastKickReason;
};
