// Copyright Bharat project. All rights reserved.

#pragma once

#include "Character/BharatCharacterTypes.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"

#include "BharatProgressionComponent.generated.h"

class FJsonObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatLevelUpEvent, int32, NewLevel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatProgressionEvent);

/**
 * Level 1-100, six skills and the two reputations, on ABharatPlayerState so it survives respawns
 * (docs/01_Game_design.md, "Progression"). Server-authoritative; the level is public, the rest is owner-only.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatProgressionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatProgressionComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/**
	 * Server: adds XP. BonusPercent is the sum of VIP, pass and event bonuses; the total bonus is capped at the perk cap
	 * (10%), so nothing sold can matter more than that.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Progression")
	void AddXp(int64 Amount, float BonusPercent = 0.f);

	/** Server: practice of one skill; gains shrink as the skill grows. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Progression")
	void AddSkillXp(EBharatSkill Skill, float Xp);

	/** Server: changes Civic or Street reputation, clamped to -100..100. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Progression")
	void AddReputation(EBharatReputationAxis Axis, int32 Delta);

	UFUNCTION(BlueprintPure, Category = "Bharat|Progression")
	int32 GetLevel() const { return Level; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Progression")
	int64 GetTotalXp() const { return TotalXp; }

	/** XP earned inside the current level, and what the level needs (0 at the maximum level). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Progression")
	void GetLevelProgress(int64& OutXpIntoLevel, int64& OutXpToNext) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Progression")
	float GetSkill(EBharatSkill Skill) const;

	/** 0..10: the advantage a skill gives. Never more than the cap in economy.json. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Progression")
	float GetPerkPercent(EBharatSkill Skill) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Progression")
	int32 GetReputation(EBharatReputationAxis Axis) const;

	/** Server: values from srv_session_validate. */
	void Initialise(int64 InTotalXp, int32 InCivic, int32 InStreet);

	/** "skills" object of the saved state. */
	TSharedRef<FJsonObject> SaveSkills() const;
	void LoadSkills(const FJsonObject& Skills);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Progression")
	FBharatLevelUpEvent OnLevelUp;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Progression")
	FBharatProgressionEvent OnProgressionChanged;

protected:
	UFUNCTION()
	void OnRep_Level(int32 OldLevel);

	UFUNCTION()
	void OnRep_Progression();

private:
	bool HasAuthority() const { return GetOwner() && GetOwner()->HasAuthority(); }
	void PushToProfile() const;

	UPROPERTY(ReplicatedUsing = OnRep_Level)
	int32 Level = 1;

	UPROPERTY(ReplicatedUsing = OnRep_Progression)
	int64 TotalXp = 0;

	/** EBharatSkill order, 0..100. */
	UPROPERTY(ReplicatedUsing = OnRep_Progression)
	TArray<float> Skills;

	UPROPERTY(ReplicatedUsing = OnRep_Progression)
	int32 CivicReputation = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Progression)
	int32 StreetReputation = 0;
};
