// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "Core/DabdabaTypes.h"
#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"

#include "DabdabaPlayerState.generated.h"

class UDabdabaProgressionComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaPlayerStateEvent);

/** The validated player (srv_session_validate): the full profile for the owner, only public facts for everyone else. */
UCLASS()
class DABDABA_API ADabdabaPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	ADabdabaPlayerState();

	virtual void PreInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Complete on the server and for the owner. On other clients only the default values. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	const FDabdabaPlayerProfile& GetProfile() const { return Profile; }

	/** Public: other systems address players by character id. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	const FString& GetCharacterId() const { return PublicCharacterId; }

	/** Public: Nakama user id, for reporting and blocking. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	const FString& GetNakamaUserId() const { return PublicUserId; }

	/** Public: may not be robbed or attacked. Also drives the "New in town" tag. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	bool IsNewPlayerProtected() const { return bNewInTown; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	FText GetPublicName() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	EDabdabaFaction GetPublicFaction() const { return PublicFaction; }

	/** Public: still in the prologue, so alone in the story. Others do not see or meet this player (Story/DabdabaStoryDirector.h). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	bool IsInPrologue() const { return bInPrologue; }

	/** Server: from the saved story only. */
	void SetInPrologue(bool bNow) { bInPrologue = bNow; }

	/** "New in town" (economy.json new_player_protection.tag) while protected, empty otherwise. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	FText GetStatusTag() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Player")
	UDabdabaProgressionComponent* GetProgression() const { return Progression; }

	/** Server: replaces the profile and refreshes the public facts. */
	void SetProfile(const FDabdabaPlayerProfile& NewProfile);

	/** Server: items the character may wear. Starter clothing is always allowed. */
	void SetWardrobe(const TArray<FName>& ItemIds);
	bool OwnsClothing(FName ItemId) const;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Player")
	FDabdabaPlayerStateEvent OnProfileChanged;

protected:
	UFUNCTION()
	void OnRep_Profile();

	UFUNCTION()
	void OnRep_Public();

private:
	void RefreshProtection();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UDabdabaProgressionComponent> Progression;

	UPROPERTY(ReplicatedUsing = OnRep_Profile)
	FDabdabaPlayerProfile Profile;

	UPROPERTY(ReplicatedUsing = OnRep_Public)
	FString PublicCharacterId;

	UPROPERTY(ReplicatedUsing = OnRep_Public)
	FString PublicUserId;

	UPROPERTY(ReplicatedUsing = OnRep_Public)
	FString PublicName;

	UPROPERTY(ReplicatedUsing = OnRep_Public)
	EDabdabaFaction PublicFaction = EDabdabaFaction::None;

	UPROPERTY(ReplicatedUsing = OnRep_Public)
	bool bNewInTown = false;

	UPROPERTY(Replicated)
	bool bInPrologue = false;

	/** Owned clothing, for the owner's wardrobe screen and the server's check. */
	UPROPERTY(ReplicatedUsing = OnRep_Profile)
	TArray<FName> Wardrobe;

	FTimerHandle ProtectionTimer;
};
