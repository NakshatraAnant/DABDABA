// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistoryPoliceCheck.h"

#include "CollisionQueryParams.h"
#include "Components/SceneComponent.h"
#include "Core/DabdabaCollision.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "History/DabdabaHistoryTypes.h"

ADabdabaHistoryPoliceCheck::ADabdabaHistoryPoliceCheck()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

dabdaba::rules::history::EStealthEvent ADabdabaHistoryPoliceCheck::Observe(const dabdaba::rules::history::FStealthConfig& Config, const FSubject& Subject,
	float CrowdRadiusM, float RunningSpeedMps, float DeltaSeconds)
{
	if (!Subject.Pawn)
	{
		return dabdaba::rules::history::EStealthEvent::None;
	}
	const FVector Eye = GetActorLocation() + FVector(0.0, 0.0, EyeHeight);
	const FVector Target = Subject.Pawn->GetPawnViewLocation();
	const FVector ToTarget = Target - Eye;

	dabdaba::rules::history::FStealthObservation Observation;
	Observation.DistanceM = ToTarget.Size() / 100.0;
	Observation.AngleDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(ToTarget.GetSafeNormal2D(), GetActorForwardVector().GetSafeNormal2D()), -1.0, 1.0)));
	Observation.ContrabandCount = Subject.Contraband;
	Observation.Concealment = Subject.Concealment;
	Observation.bRunning = Subject.Pawn->GetVelocity().Size2D() > RunningSpeedMps * 100.f;
	Observation.bLineOfSight = false;

	// The trace and the crowd count are only worth their cost for someone in view.
	if (Observation.DistanceM <= Config.ViewRangeM)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaHistoryPoliceCheck), false, this);
		Params.AddIgnoredActor(Subject.Pawn);
		Observation.bLineOfSight = !GetWorld()->LineTraceTestByChannel(Eye, Target, DabdabaCollision::LineOfSight, Params);
		const double CrowdRadiusSq = FMath::Square(static_cast<double>(CrowdRadiusM) * 100.0);
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(DabdabaHistoryTags::Civilian) && FVector::DistSquared(It->GetActorLocation(), Subject.Pawn->GetActorLocation()) <= CrowdRadiusSq)
			{
				++Observation.NearbyCrowd;
			}
		}
	}
	return dabdaba::rules::history::StepSuspicion(Config, States.FindOrAdd(Subject.Pawn), Observation, DeltaSeconds);
}

double ADabdabaHistoryPoliceCheck::GetSuspicion(const APawn* Pawn) const
{
	const dabdaba::rules::history::FStealthState* State = States.Find(Pawn);
	return State ? State->Suspicion : 0.0;
}
