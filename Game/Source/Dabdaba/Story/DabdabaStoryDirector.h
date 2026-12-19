// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Rules/CampaignRules.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaStoryDirector.generated.h"

class ADabdabaCharacter;
class ADabdabaPlayerState;
class ADabdabaStoryGuard;
class ADabdabaStoryPoint;
class FJsonObject;
class UDabdabaStoryMissionDefinition;

/**
 * The campaign of this world: the mission graph, the points and guards in the level, and the private layer that keeps a
 * player alone until the prologue is done. Each player's own progress is in UDabdabaStoryComponent; the backend owns
 * the saved copy and every reward.
 */
UCLASS()
class DABDABA_API UDabdabaStoryDirector : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDabdabaStoryDirector* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- The graph ---------------------------------------------------------------------------------------------

	const UDabdabaStoryMissionDefinition* GetMission(FName MissionId) const;
	/** Every mission in story order. */
	const TArray<TObjectPtr<UDabdabaStoryMissionDefinition>>& GetMissions() const;
	const std::vector<dabdaba::rules::story::FStoryMission>& GetRules() const;
	/** The next open mission that is not done: a chapter of the past, or a mission of the present. */
	const UDabdabaStoryMissionDefinition* FindNext(const TArray<FName>& Done, bool bChapter) const;

	/** One line of a scene, in order. */
	struct FLine
	{
		FName Id;
		FName Speaker;
	};
	TArray<FLine> GetScene(FName MissionId, FName Scene) const;

	// ---- The level ---------------------------------------------------------------------------------------------

	void RegisterPoint(ADabdabaStoryPoint* Point);
	void UnregisterPoint(ADabdabaStoryPoint* Point);
	void RegisterGuard(ADabdabaStoryGuard* Guard);
	void UnregisterGuard(ADabdabaStoryGuard* Guard);
	ADabdabaStoryPoint* FindPoint(FName PointId, int32 Index = 0) const;
	/** Every point with this id, or that reports the event of this id, by index. */
	TArray<ADabdabaStoryPoint*> FindPoints(FName PointId) const;
	TArray<ADabdabaStoryGuard*> FindGuards(FName PointId) const;

	// ---- The private layer -------------------------------------------------------------------------------------

	/** True when these two players must not meet: one of them is still in the prologue. */
	static bool AreApart(const ADabdabaPlayerState* A, const ADabdabaPlayerState* B);

	// ---- Sound -------------------------------------------------------------------------------------------------

	/** Client: plays the family lullaby in the version of an era. Silent until the recording exists. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Story")
	void PlayLullaby(FName LullabyId);

	/** Client: plays a recorded line if there is one. Returns its length in seconds, or 0. */
	float PlayVoice(const FString& AssetPath);

private:
	/** What a body blocked before the private layer let others pass through it. */
	struct FBlocking
	{
		TEnumAsByte<ECollisionResponse> Pawns = ECR_Block;
		TEnumAsByte<ECollisionResponse> Vehicles = ECR_Block;
	};

	void EnsureLoaded() const;
	void HandlePlayerReady(ADabdabaCharacter* Character, const TSharedPtr<FJsonObject>& Session);
	void RefreshPrivateLayer();
	/** Hides or shows, and stops or allows pushing. Only undoes what this layer did itself. */
	void SetApart(AActor* Actor, bool bHide, bool bNoPushing);

	UPROPERTY(Transient) mutable TArray<TObjectPtr<UDabdabaStoryMissionDefinition>> Missions;
	mutable std::vector<dabdaba::rules::story::FStoryMission> Rules;
	mutable bool bLoaded = false;

	TArray<TWeakObjectPtr<ADabdabaStoryPoint>> Points;
	TArray<TWeakObjectPtr<ADabdabaStoryGuard>> Guards;
	TSet<TWeakObjectPtr<AActor>> Hidden;
	TMap<TWeakObjectPtr<AActor>, FBlocking> Ghosts;
	float UntilRefresh = 0.f;
};
