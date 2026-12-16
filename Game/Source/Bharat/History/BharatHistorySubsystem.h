// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "History/BharatHistoryTypes.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatHistorySubsystem.generated.h"

class ABharatHeritageSite;
class UBharatHistoryMissionDefinition;
struct FBharatRpcResult;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatHistoryMissionCompleted, const FBharatHistoryCompletion&, Completion);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatHistoryMissionOffered, FName, MissionId, FName, PlaceId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatHistoryStartFailed, const FText&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatHistoryProgressUpdated);

/**
 * History missions in a world (docs/dev/CONTRACTS.md section 9). In the city it offers missions at heritage sites,
 * starts a session through history_start_session and travels to it, and knows the player's badges and guide licences.
 * In a session-server world ABharatHistoryGameMode registers the running mission here, and the subsystem answers the
 * damage policy that Combat asks before applying any hit.
 */
UCLASS()
class BHARAT_API UBharatHistorySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UBharatHistorySubsystem* Get(const UObject* WorldContext);

	virtual void Deinitialize() override;

	// ---- CONTRACTS surface -------------------------------------------------------------------------------------

	/** Client: whether the local player may start this mission now, and why not. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|History")
	bool CanStartMission(FName MissionId, FText& OutReason) const;

	/** Client: asks the backend for a session server and travels there; the city spot is remembered for the return. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|History")
	void StartMission(FName MissionId);

	/** Client: joins a session this player was invited to (party invite notification); works from any spot in the city. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|History")
	void JoinSession(const FString& SessionId);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|History")
	FBharatHistoryMissionCompleted OnMissionCompleted;

	// ---- Missions and places -----------------------------------------------------------------------------------

	/** The definition for a mission id (asset if one exists, else built from the HistoryMissions table). */
	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	UBharatHistoryMissionDefinition* GetMission(FName MissionId) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	TArray<UBharatHistoryMissionDefinition*> GetAllMissions() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	TArray<FName> GetMissionsAtPlace(FName PlaceId) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	bool GetPlace(FName PlaceId, FBharatHistoryPlaceRow& OutPlace) const;

	/** Rules problems of a mission; a mission with problems can never start. */
	TArray<FString> GetRuleProblems(FName MissionId) const;

	/** Rechecks every mission against the rules and logs the result. Returns the number of invalid missions. */
	int32 ValidateAllMissions() const;

	// ---- Heritage sites (client) -------------------------------------------------------------------------------

	/** Called by ABharatHeritageSite when the local player enters or leaves its trigger. */
	void SetActiveHeritageSite(ABharatHeritageSite* Site);
	void ClearActiveHeritageSite(ABharatHeritageSite* Site);

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	ABharatHeritageSite* GetActiveHeritageSite() const { return ActiveSite.Get(); }

	/** Friends who come along (co-op up to the mission's player cap). Set by the party UI before StartMission. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|History")
	void SetPartyUserIds(const TArray<FString>& UserIds) { PartyUserIds = UserIds; }

	UPROPERTY(BlueprintAssignable, Category = "Bharat|History")
	FBharatHistoryMissionOffered OnMissionOffered;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|History")
	FBharatHistoryStartFailed OnStartFailed;

	// ---- Progress, badges and the tourist-guide job hook (client) ----------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "Bharat|History")
	void RefreshProgress();

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	bool HasGuideLicence(FName PlaceId) const;

	/** Job hook: a player who completed a site's mission and quiz may work as a licensed guide there (docs/05). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|History")
	bool CanWorkAsGuide(FName PlaceId, FText& OutReason) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	TArray<FName> GetBadges() const { return Badges; }

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	TArray<FName> GetCompletedMissions() const { return CompletedMissions; }

	UPROPERTY(BlueprintAssignable, Category = "Bharat|History")
	FBharatHistoryProgressUpdated OnProgressUpdated;

	/** Client: the session server reported completion (from UBharatHistoryPlayerComponent). */
	void NotifyMissionCompleted(const FBharatHistoryCompletion& Completion);

	// ---- Running mission (session server) ----------------------------------------------------------------------

	/** Set by ABharatHistoryGameMode on the session server. */
	void SetActiveMission(UBharatHistoryMissionDefinition* Definition);

	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	UBharatHistoryMissionDefinition* GetActiveMission() const { return ActiveMission; }

	/**
	 * The damage policy (docs/05 rules 2, 3 and 5). Combat must ask before applying a hit in any world:
	 * places of worship, civilians and sacred figures are never damaged; in a mission world only armies are, and only
	 * in fighting missions; there is no friendly fire.
	 */
	UFUNCTION(BlueprintPure, Category = "Bharat|History")
	bool IsDamageAllowed(const AActor* Instigator, const AActor* Target) const;

	/** Combat reports a defeated enemy so defeat objectives progress. Server only. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|History")
	void ReportEnemyDefeated(AActor* Enemy);

private:
	void EnsureLoaded() const;
	/** Travels when the session server is up; while it is still being deployed, asks again every few seconds. */
	void HandleSessionGrant(const FBharatRpcResult& Result, FTransform ReturnTransform);
	void PollSession(FString SessionId, FTransform ReturnTransform);
	void FailStart(const FText& Reason);
	void HandleProgress(const FBharatRpcResult& Result);

	UPROPERTY(Transient)
	mutable TMap<FName, TObjectPtr<UBharatHistoryMissionDefinition>> Missions;

	mutable TMap<FName, FBharatHistoryPlaceRow> Places;
	mutable TMap<FName, TArray<FString>> RuleProblems;
	mutable bool bLoaded = false;

	TWeakObjectPtr<ABharatHeritageSite> ActiveSite;
	TArray<FString> PartyUserIds;
	bool bStartPending = false;
	int32 PollsLeft = 0;
	FTimerHandle PollTimer;

	TArray<FName> Badges;
	TArray<FName> CompletedMissions;
	TArray<FName> GuideLicencePlaces;

	UPROPERTY(Transient)
	TObjectPtr<UBharatHistoryMissionDefinition> ActiveMission;
};
