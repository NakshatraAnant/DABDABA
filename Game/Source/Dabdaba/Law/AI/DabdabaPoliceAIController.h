// Copyright DABDABA. All rights reserved.

#pragma once

#include "AIController.h"
#include "CoreMinimal.h"

#include "DabdabaPoliceAIController.generated.h"

class ADabdabaCharacter;
class ADabdabaPatrolRoute;
class UStateTreeAIComponent;

/**
 * Brain of one NPC police unit. It knows its suspect, where it last saw them and how to act; the State Tree
 * (docs/manual/WS-F.md gives the exact layout) decides when. The controller first drives a jeep or walks: a vehicle unit
 * steps out near the suspect by possessing a new officer on foot.
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaPoliceAIController : public AAIController
{
	GENERATED_BODY()

public:
	ADabdabaPoliceAIController();

	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void Tick(float DeltaSeconds) override;

	// ---- Orders from dispatch
	void AssignSuspect(ADabdabaCharacter* InSuspect, bool bInSpecialUnit);
	void ClearSuspect();
	void SetPatrolRoute(ADabdabaPatrolRoute* Route) { PatrolRoute = Route; }
	void SetResponseUnit(bool bInResponse) { bResponseUnit = bInResponse; }

	// ---- Knowledge, for the State Tree
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI") ADabdabaCharacter* GetSuspect() const { return Suspect.Get(); }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI") FVector GetLastKnownLocation() const { return LastKnownLocation; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI") bool CanSeeSuspect() const { return bSeesSuspect; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI") int32 GetSuspectFirLevel() const;
	/** Centimetres to the suspect, or a very large number without one. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI") float GetSuspectDistance() const;
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI") bool IsDriving() const;
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI") bool IsSuspectDriving() const;
	/** Force is allowed: the suspect holds a gun, or the FIR is 4 or higher and they have not given up. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI") bool MayUseForce() const;
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI") bool IsSpecialUnit() const { return bSpecialUnit; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Police AI") bool IsResponseUnit() const { return bResponseUnit; }
	/** Server seconds since the unit last had something to do. */
	double GetIdleSeconds() const;
	/** A player officer is close enough to make this arrest, so the NPC stands by. */
	bool ShouldYieldToPlayerOfficer() const;

	// ---- Actions, called by State Tree tasks every tick. Each returns true when it is finished.
	bool StepPatrol();
	bool StepRespond();
	bool StepPursueOnFoot();
	/** Drives toward the suspect. True when close and slow enough to step out. */
	bool StepPursueInVehicle();
	/** Steps out of the vehicle next to it. False when no officer could be spawned. */
	bool Dismount();
	/** Cuffs the suspect, waits for transport, books them. True when they are booked. */
	bool StepArrest();
	void StepEngage();
	/** Stops moving, braking a vehicle. */
	void HoldPosition();

private:
	void UpdateKnowledge();
	bool MoveNear(const FVector& Location, float RadiusCm);
	FVector NextDrivePoint(const FVector& Goal);
	void ApplyDrive(double Throttle, double Steering, double Brake) const;

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Police AI") TObjectPtr<UStateTreeAIComponent> StateTree;

	TWeakObjectPtr<ADabdabaCharacter> Suspect;
	TWeakObjectPtr<ADabdabaPatrolRoute> PatrolRoute;
	FVector LastKnownLocation = FVector::ZeroVector;
	FVector DrivePoint = FVector::ZeroVector;
	double LastBusyS = 0.0;
	double CuffedAtS = -1.0;
	double NextPathS = 0.0;
	double KnowledgeAccumulator = 0.0;
	int32 PatrolIndex = 0;
	bool bSeesSuspect = false;
	bool bSpecialUnit = false;
	bool bResponseUnit = false;
};
