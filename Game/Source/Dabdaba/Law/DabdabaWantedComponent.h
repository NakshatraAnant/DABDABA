// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Law/DabdabaLawTypes.h"

#include "DabdabaWantedComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaWantedLevelChanged, int32, NewLevel, int32, OldLevel);

/**
 * FIR level of one character (docs/dev/CONTRACTS.md section 9). The server raises it through UDabdabaLawSubsystem and
 * clears it when the character stays out of sight of police and cameras for the level's clear time (wanted.json).
 * Also remembers recent attacks and interactions, which decide roleplay context and new-player protection.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaWantedComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaWantedComponent();

	static UDabdabaWantedComponent* Get(const AActor* Actor);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	int32 GetFirLevel() const { return FirLevel; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	bool IsPoliceNearby() const { return bPoliceNearby; }

	/** 0..1 towards clearing, for the HUD ring. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Law")
	float GetClearProgress() const { return ClearProgress; }

	/** Crimes on the current FIR, in order, for srv_arrest_record. Server only. */
	const TArray<FName>& GetActiveCharges() const { return ActiveCharges; }

	/** Server: applies a crime at the given FIR level and returns the new level. */
	int32 ApplyCrime(FName CrimeId, int32 CrimeLevel);

	/** Server: clears the FIR after an arrest, jail or hospital respawn. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Law")
	void ClearWanted();

	/** Server: debug and tests only. */
	void DebugSetLevel(int32 Level);

	/** Server: this character hurt, aimed at or robbed Victim. Marks it as engaged (gives up new-player protection). */
	void NoteAggression(AActor* Victim);

	/** Server: Attacker hurt or aimed at this character. */
	void NoteAttackedBy(AActor* Attacker);

	/** Server: this character talked to Other (voice, text or emote). Social systems call this. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Dabdaba|Law")
	void NoteInteraction(AActor* Other);

	bool WasAttackedBy(const AActor* Attacker, float WindowSeconds) const;
	bool HadInteractionWith(const AActor* Other, float WindowSeconds) const;

	/** True when this character chose to take part in violence or crime recently, or is wanted. */
	bool HasEngaged(float WindowSeconds) const;

	/**
	 * A player reports a crime they saw (docs/01_Game_design.md: "players who report it"). Counts only if the reporter
	 * was close enough to see one of the suspect's open cases.
	 */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Law")
	void ServerReportWitnessedCrime(APawn* Suspect);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Law")
	FDabdabaWantedLevelChanged OnFirLevelChanged;

	/** Pure check used by the tick and tests: can any of the given police see the target point? */
	static bool IsSeenByAny(const UWorld* World, const FVector& TargetEyes, const AActor* Target, const TArray<APawn*>& Police, float SightCm);

protected:
	UFUNCTION()
	void OnRep_FirLevel(int32 OldLevel);

	void SetLevel(int32 NewLevel);
	void UpdateVisibility(float DeltaSeconds);
	double Now() const;

	UPROPERTY(ReplicatedUsing = OnRep_FirLevel, BlueprintReadOnly, Category = "Dabdaba|Law")
	int32 FirLevel = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Law")
	bool bPoliceNearby = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Law")
	float ClearProgress = 0.f;

private:
	dabdaba::rules::FWantedState State;
	TArray<FName> ActiveCharges;
	double LastAggressionTime = -1.0e9;
	TMap<TWeakObjectPtr<AActor>, double> RecentAttackers;
	TMap<TWeakObjectPtr<AActor>, double> RecentInteractions;
	float VisibilityAccumulator = 0.f;
};
