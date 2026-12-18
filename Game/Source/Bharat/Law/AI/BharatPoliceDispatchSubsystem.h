// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatPoliceDispatchSubsystem.generated.h"

class ABharatCharacter;
class ABharatPatrolRoute;
class ABharatPoliceAIController;
class ABharatRoadblock;
class UBharatFactionComponent;

/**
 * Police control room of one city server. Sends NPC units after wanted players by FIR level (wanted.json), fewer when
 * player police are on duty; sets roadblocks from FIR 3 and lets a senior player officer call the special unit at FIR 4.
 */
UCLASS()
class BHARAT_API UBharatPoliceDispatchSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** A rank 6+ officer calls the special unit on a FIR 4 suspect. OutReason is the message for the caller. */
	bool CallSpecialUnit(UBharatFactionComponent* Caller, ABharatCharacter* Suspect, FText& OutReason);

	/** NPC units a level needs right now, after back-fill. */
	int32 GetWantedUnits(int32 FirLevel) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Police AI")
	int32 GetUnitCount() const;

	int32 GetAssignedUnits(const ABharatCharacter* Suspect) const;

	void RegisterUnit(ABharatPoliceAIController* Unit);
	void RegisterRoute(ABharatPatrolRoute* Route);
	void UnregisterRoute(ABharatPatrolRoute* Route);

	/** Spawns an officer's body without a controller. Null when no class is set or the spot is blocked. */
	APawn* SpawnOfficerBody(const FVector& Location, const FRotator& Rotation, bool bSpecial);
	/** An empty vehicle or a fallen officer leaves after law.npc_despawn_s. */
	void ScheduleRemoval(APawn* Body) const;

	/** One dispatch round. Runs on a timer; public for the debug command and tests. */
	void RunDispatch();

private:
	ABharatPoliceAIController* SpawnUnit(const FVector& Near, bool bSpecial, bool bInVehicle);
	ABharatPoliceAIController* FindIdleUnit(const FVector& Near) const;
	bool FindSpawnPoint(const FVector& Near, FVector& OutLocation) const;
	void ServeSuspect(ABharatCharacter* Suspect, int32 Level);
	void PlaceRoadblock(const ABharatCharacter* Suspect);
	void UpdatePatrols();
	void DespawnIdle();
	bool IsPlayerNear(const FVector& Location, float RangeCm) const;
	void DestroyUnit(ABharatPoliceAIController* Unit) const;

	struct FPatrol
	{
		TWeakObjectPtr<ABharatPatrolRoute> Route;
		TWeakObjectPtr<ABharatPoliceAIController> Officer;
	};

	TArray<TWeakObjectPtr<ABharatPoliceAIController>> Units;
	TArray<FPatrol> Patrols;
	TMap<TWeakObjectPtr<const ABharatCharacter>, double> NextRoadblockS;
	double NextSpecialUnitS = 0.0;
	FTimerHandle DispatchTimer;
	bool bLoggedMissingClass = false;
};
