// Copyright Bharat project. All rights reserved.

#pragma once

#include "Core/BharatTypes.h"
#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"

#include "BharatPlayerState.generated.h"

class UBharatProgressionComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatPlayerStateEvent);

/** The validated player (srv_session_validate): the full profile for the owner, only public facts for everyone else. */
UCLASS()
class BHARAT_API ABharatPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	ABharatPlayerState();

	virtual void PreInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Complete on the server and for the owner. On other clients only the default values. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Player")
	const FBharatPlayerProfile& GetProfile() const { return Profile; }

	/** Public: other systems address players by character id. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Player")
	const FString& GetCharacterId() const { return PublicCharacterId; }

	/** Public: Nakama user id, for reporting and blocking. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Player")
	const FString& GetNakamaUserId() const { return PublicUserId; }

	/** Public: may not be robbed or attacked. Also drives the "New in town" tag. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Player")
	bool IsNewPlayerProtected() const { return bNewInTown; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Player")
	FText GetPublicName() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Player")
	EBharatFaction GetPublicFaction() const { return PublicFaction; }

	/** "New in town" (economy.json new_player_protection.tag) while protected, empty otherwise. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Player")
	FText GetStatusTag() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Player")
	UBharatProgressionComponent* GetProgression() const { return Progression; }

	/** Server: replaces the profile and refreshes the public facts. */
	void SetProfile(const FBharatPlayerProfile& NewProfile);

	/** Server: items the character may wear. Starter clothing is always allowed. */
	void SetWardrobe(const TArray<FName>& ItemIds);
	bool OwnsClothing(FName ItemId) const;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Player")
	FBharatPlayerStateEvent OnProfileChanged;

protected:
	UFUNCTION()
	void OnRep_Profile();

	UFUNCTION()
	void OnRep_Public();

private:
	void RefreshProtection();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBharatProgressionComponent> Progression;

	UPROPERTY(ReplicatedUsing = OnRep_Profile)
	FBharatPlayerProfile Profile;

	UPROPERTY(ReplicatedUsing = OnRep_Public)
	FString PublicCharacterId;

	UPROPERTY(ReplicatedUsing = OnRep_Public)
	FString PublicUserId;

	UPROPERTY(ReplicatedUsing = OnRep_Public)
	FString PublicName;

	UPROPERTY(ReplicatedUsing = OnRep_Public)
	EBharatFaction PublicFaction = EBharatFaction::None;

	UPROPERTY(ReplicatedUsing = OnRep_Public)
	bool bNewInTown = false;

	/** Owned clothing, for the owner's wardrobe screen and the server's check. */
	UPROPERTY(ReplicatedUsing = OnRep_Profile)
	TArray<FName> Wardrobe;

	FTimerHandle ProtectionTimer;
};
