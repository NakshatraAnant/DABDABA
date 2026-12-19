// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "History/DabdabaHistoryTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaHistorySubsystem.generated.h"

class ADabdabaHeritageSite;
class UDabdabaHistoryMissionDefinition;
struct FDabdabaRpcResult;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaHistoryMissionCompleted, const FDabdabaHistoryCompletion&, Completion);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaHistoryMissionOffered, FName, MissionId, FName, PlaceId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaHistoryStartFailed, const FText&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaHistoryProgressUpdated);

/**
 * History missions in a world (docs/dev/CONTRACTS.md section 9). In the city it offers missions at heritage sites,
 * starts a session through history_start_session and travels to it, and knows the player's badges and guide licences.
 * In a session-server world ADabdabaHistoryGameMode registers the running mission here, and the subsystem answers the
 * damage policy that Combat asks before applying any hit.
 */
UCLASS()
class DABDABA_API UDabdabaHistorySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDabdabaHistorySubsystem* Get(const UObject* WorldContext);

	virtual void Deinitialize() override;

	// ---- CONTRACTS surface -------------------------------------------------------------------------------------

	/** Client: whether the local player may start this mission now, and why not. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|History")
	bool CanStartMission(FName MissionId, FText& OutReason) const;

	/** Client: asks the backend for a session server and travels there; the city spot is remembered for the return. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|History")
	void StartMission(FName MissionId);

	/** Client: joins a session this player was invited to (party invite notification); works from any spot in the city. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|History")
	void JoinSession(const FString& SessionId);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|History")
	FDabdabaHistoryMissionCompleted OnMissionCompleted;

	// ---- Missions and places -----------------------------------------------------------------------------------

	/** The definition for a mission id (asset if one exists, else built from the HistoryMissions table). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	UDabdabaHistoryMissionDefinition* GetMission(FName MissionId) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	TArray<UDabdabaHistoryMissionDefinition*> GetAllMissions() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	TArray<FName> GetMissionsAtPlace(FName PlaceId) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool GetPlace(FName PlaceId, FDabdabaHistoryPlaceRow& OutPlace) const;

	/** Rules problems of a mission; a mission with problems can never start. */
	TArray<FString> GetRuleProblems(FName MissionId) const;

	/** Rechecks every mission against the rules and logs the result. Returns the number of invalid missions. */
	int32 ValidateAllMissions() const;

	// ---- Heritage sites (client) -------------------------------------------------------------------------------

	/** Called by ADabdabaHeritageSite when the local player enters or leaves its trigger. */
	void SetActiveHeritageSite(ADabdabaHeritageSite* Site);
	void ClearActiveHeritageSite(ADabdabaHeritageSite* Site);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	ADabdabaHeritageSite* GetActiveHeritageSite() const { return ActiveSite.Get(); }

	/** Friends who come along (co-op up to the mission's player cap). Set by the party UI before StartMission. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|History")
	void SetPartyUserIds(const TArray<FString>& UserIds) { PartyUserIds = UserIds; }

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|History")
	FDabdabaHistoryMissionOffered OnMissionOffered;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|History")
	FDabdabaHistoryStartFailed OnStartFailed;

	// ---- Progress, badges and the tourist-guide job hook (client) ----------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|History")
	void RefreshProgress();

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool HasGuideLicence(FName PlaceId) const;

	/** Job hook: a player who completed a site's mission and quiz may work as a licensed guide there (docs/05). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|History")
	bool CanWorkAsGuide(FName PlaceId, FText& OutReason) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	TArray<FName> GetBadges() const { return Badges; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	TArray<FName> GetCompletedMissions() const { return CompletedMissions; }

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|History")
	FDabdabaHistoryProgressUpdated OnProgressUpdated;

	/** Client: the session server reported completion (from UDabdabaHistoryPlayerComponent). */
	void NotifyMissionCompleted(const FDabdabaHistoryCompletion& Completion);

	// ---- Running mission (session server) ----------------------------------------------------------------------

	/** Set by ADabdabaHistoryGameMode on the session server. */
	void SetActiveMission(UDabdabaHistoryMissionDefinition* Definition);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	UDabdabaHistoryMissionDefinition* GetActiveMission() const { return ActiveMission; }

	/**
	 * The damage policy (docs/05 rules 2, 3 and 5). Combat must ask before applying a hit in any world:
	 * places of worship, civilians and sacred figures are never damaged; in a mission world only armies are, and only
	 * in fighting missions; there is no friendly fire.
	 */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	/** The story has reached this mission, so the Bahi's page leads into it from anywhere in the city. */
	bool IsOpenChapter(FName MissionId) const;

	bool IsDamageAllowed(const AActor* Instigator, const AActor* Target) const;

	/** Combat reports a defeated enemy so defeat objectives progress. Server only. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|History")
	void ReportEnemyDefeated(AActor* Enemy);

private:
	void EnsureLoaded() const;
	/** Travels when the session server is up; while it is still being deployed, asks again every few seconds. */
	void HandleSessionGrant(const FDabdabaRpcResult& Result, FTransform ReturnTransform);
	void PollSession(FString SessionId, FTransform ReturnTransform);
	void FailStart(const FText& Reason);
	void HandleProgress(const FDabdabaRpcResult& Result);

	UPROPERTY(Transient)
	mutable TMap<FName, TObjectPtr<UDabdabaHistoryMissionDefinition>> Missions;

	mutable TMap<FName, FDabdabaHistoryPlaceRow> Places;
	mutable TMap<FName, TArray<FString>> RuleProblems;
	mutable bool bLoaded = false;

	TWeakObjectPtr<ADabdabaHeritageSite> ActiveSite;
	TArray<FString> PartyUserIds;
	bool bStartPending = false;
	int32 PollsLeft = 0;
	FTimerHandle PollTimer;

	TArray<FName> Badges;
	TArray<FName> CompletedMissions;
	TArray<FName> GuideLicencePlaces;

	UPROPERTY(Transient)
	TObjectPtr<UDabdabaHistoryMissionDefinition> ActiveMission;
};
