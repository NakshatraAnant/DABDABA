// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/HistoryMechanics.h"

#include "DabdabaHistoryPoliceCheck.generated.h"

class APawn;
class USceneComponent;

/**
 * A street check by the colonial police. It watches along its forward axis and grows suspicious of the people it sees;
 * players pass by walking, using the crowd and hiding what they carry. Nobody can fight it.
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaHistoryPoliceCheck : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaHistoryPoliceCheck();

	/** What the check needs to know about one person passing. */
	struct FSubject
	{
		const APawn* Pawn = nullptr;
		int32 Contraband = 0;
		double Concealment = 0.0;
	};

	/** Server: one step for one person. CrowdRadiusM and RunningSpeedMps come from the mission's data. */
	dabdaba::rules::history::EStealthEvent Observe(const dabdaba::rules::history::FStealthConfig& Config, const FSubject& Subject,
		float CrowdRadiusM, float RunningSpeedMps, float DeltaSeconds);

	double GetSuspicion(const APawn* Pawn) const;

	/** Server: forgets everyone (checkpoint restart). */
	void ResetSuspicion() { States.Reset(); }

protected:
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|History")
	TObjectPtr<USceneComponent> Root;

	/** Eye height of a standing constable, in centimetres. */
	UPROPERTY(EditAnywhere, Category = "Dabdaba|History")
	float EyeHeight = 165.f;

	TMap<TWeakObjectPtr<const APawn>, dabdaba::rules::history::FStealthState> States;
};
