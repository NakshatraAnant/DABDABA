// Copyright Dabdaba project. All rights reserved.

#pragma once

#include "Character/DabdabaCharacterTypes.h"
#include "Components/ActorComponent.h"
#include "CoreMinimal.h"

#include "DabdabaProgressionComponent.generated.h"

class FJsonObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaLevelUpEvent, int32, NewLevel);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaProgressionEvent);

/**
 * Level 1-100, six skills and the two reputations, on ADabdabaPlayerState so it survives respawns
 * (docs/01_Game_design.md, "Progression"). Server-authoritative; the level is public, the rest is owner-only.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaProgressionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaProgressionComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/**
	 * Server: adds XP. BonusPercent is the sum of VIP, pass and event bonuses; the total bonus is capped at the perk cap
	 * (10%), so nothing sold can matter more than that.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Progression")
	void AddXp(int64 Amount, float BonusPercent = 0.f);

	/** Server: practice of one skill; gains shrink as the skill grows. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Progression")
	void AddSkillXp(EDabdabaSkill Skill, float Xp);

	/** Server: changes Civic or Street reputation, clamped to -100..100. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Progression")
	void AddReputation(EDabdabaReputationAxis Axis, int32 Delta);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Progression")
	int32 GetLevel() const { return Level; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Progression")
	int64 GetTotalXp() const { return TotalXp; }

	/** XP earned inside the current level, and what the level needs (0 at the maximum level). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Progression")
	void GetLevelProgress(int64& OutXpIntoLevel, int64& OutXpToNext) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Progression")
	float GetSkill(EDabdabaSkill Skill) const;

	/** 0..10: the advantage a skill gives. Never more than the cap in economy.json. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Progression")
	float GetPerkPercent(EDabdabaSkill Skill) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Progression")
	int32 GetReputation(EDabdabaReputationAxis Axis) const;

	/** Server: values from srv_session_validate. */
	void Initialise(int64 InTotalXp, int32 InCivic, int32 InStreet);

	/** "skills" object of the saved state. */
	TSharedRef<FJsonObject> SaveSkills() const;
	void LoadSkills(const FJsonObject& Skills);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Progression")
	FDabdabaLevelUpEvent OnLevelUp;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Progression")
	FDabdabaProgressionEvent OnProgressionChanged;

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

	/** EDabdabaSkill order, 0..100. */
	UPROPERTY(ReplicatedUsing = OnRep_Progression)
	TArray<float> Skills;

	UPROPERTY(ReplicatedUsing = OnRep_Progression)
	int32 CivicReputation = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Progression)
	int32 StreetReputation = 0;
};
