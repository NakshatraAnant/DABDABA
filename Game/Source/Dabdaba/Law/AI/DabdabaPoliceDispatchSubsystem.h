// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaPoliceDispatchSubsystem.generated.h"

class ADabdabaCharacter;
class ADabdabaPatrolRoute;
class ADabdabaPoliceAIController;
class ADabdabaRoadblock;
class UDabdabaFactionComponent;

/**
 * Police control room of one city server. Sends NPC units after wanted players by FIR level (wanted.json), fewer when
 * player police are on duty; sets roadblocks from FIR 3 and lets a senior player officer call the special unit at FIR 4.
 */
UCLASS()
class DABDABA_API UDabdabaPoliceDispatchSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** A rank 6+ officer calls the special unit on a FIR 4 suspect. OutReason is the message for the caller. */
	bool CallSpecialUnit(UDabdabaFactionComponent* Caller, ADabdabaCharacter* Suspect, FText& OutReason);

	/** NPC units a level needs right now, after back-fill. */
	int32 GetWantedUnits(int32 FirLevel) const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI")
	int32 GetUnitCount() const;

	int32 GetAssignedUnits(const ADabdabaCharacter* Suspect) const;

	void RegisterUnit(ADabdabaPoliceAIController* Unit);
	void RegisterRoute(ADabdabaPatrolRoute* Route);
	void UnregisterRoute(ADabdabaPatrolRoute* Route);

	/** Spawns an officer's body without a controller. Null when no class is set or the spot is blocked. */
	APawn* SpawnOfficerBody(const FVector& Location, const FRotator& Rotation, bool bSpecial);
	/** An empty vehicle or a fallen officer leaves after law.npc_despawn_s. */
	void ScheduleRemoval(APawn* Body) const;

	/** One dispatch round. Runs on a timer; public for the debug command and tests. */
	void RunDispatch();

private:
	ADabdabaPoliceAIController* SpawnUnit(const FVector& Near, bool bSpecial, bool bInVehicle);
	ADabdabaPoliceAIController* FindIdleUnit(const FVector& Near) const;
	bool FindSpawnPoint(const FVector& Near, FVector& OutLocation) const;
	void ServeSuspect(ADabdabaCharacter* Suspect, int32 Level);
	void PlaceRoadblock(const ADabdabaCharacter* Suspect);
	void UpdatePatrols();
	void DespawnIdle();
	bool IsPlayerNear(const FVector& Location, float RangeCm) const;
	void DestroyUnit(ADabdabaPoliceAIController* Unit) const;

	struct FPatrol
	{
		TWeakObjectPtr<ADabdabaPatrolRoute> Route;
		TWeakObjectPtr<ADabdabaPoliceAIController> Officer;
	};

	TArray<TWeakObjectPtr<ADabdabaPoliceAIController>> Units;
	TArray<FPatrol> Patrols;
	TMap<TWeakObjectPtr<const ADabdabaCharacter>, double> NextRoadblockS;
	double NextSpecialUnitS = 0.0;
	FTimerHandle DispatchTimer;
	bool bLoggedMissingClass = false;
};
