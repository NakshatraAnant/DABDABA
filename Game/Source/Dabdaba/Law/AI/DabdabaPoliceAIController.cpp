// Copyright DABDABA. All rights reserved.

#include "Law/AI/DabdabaPoliceAIController.h"

#include "Character/DabdabaCharacter.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Combat/DabdabaCombatComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "Engine/World.h"
#include "Law/AI/DabdabaPatrolRoute.h"
#include "Law/AI/DabdabaPoliceDispatchSubsystem.h"
#include "Law/DabdabaArrestComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaJailSubsystem.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "WheeledVehiclePawn.h"

namespace
{
	constexpr double KnowledgeIntervalS = 0.25;
	constexpr float DismountSpeedKmh = 10.f;

	const FName PoliceLathi(TEXT("lathi"));
	const FName PolicePistol(TEXT("pistol_service"));
	const FName PoliceCarbine(TEXT("carbine_police"));
}

ADabdabaPoliceAIController::ADabdabaPoliceAIController()
{
	PrimaryActorTick.bCanEverTick = true;
	StateTree = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTree"));
	// Started on possession instead: the tree needs a pawn, and changing pawn (stepping out of a jeep) restarts it.
	StateTree->SetStartLogicAutomatically(false);
}

void ADabdabaPoliceAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	LastBusyS = GetWorld()->GetTimeSeconds();
	CuffedAtS = -1.0;
	if (UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>())
	{
		Law->RegisterNpcPolice(InPawn);
	}
	if (UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(InPawn))
	{
		Arrest->SetNpcPolice(true);
	}
	if (UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(InPawn))
	{
		TArray<FName> Weapons = {PoliceLathi, PolicePistol};
		if (bSpecialUnit)
		{
			Weapons.Add(PoliceCarbine);
		}
		Combat->SetNpcArmed(Weapons);
	}
	if (UDabdabaPoliceDispatchSubsystem* Dispatch = GetWorld()->GetSubsystem<UDabdabaPoliceDispatchSubsystem>())
	{
		Dispatch->RegisterUnit(this);
	}
	if (StateTree->IsRunning())
	{
		StateTree->RestartLogic();
	}
	else
	{
		StateTree->StartLogic();
	}
}

void ADabdabaPoliceAIController::OnUnPossess()
{
	if (UDabdabaLawSubsystem* Law = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaLawSubsystem>() : nullptr)
	{
		Law->UnregisterNpcPolice(GetPawn());
	}
	StateTree->StopLogic(TEXT("Unpossessed"));
	Super::OnUnPossess();
}

void ADabdabaPoliceAIController::AssignSuspect(ADabdabaCharacter* InSuspect, bool bInSpecialUnit)
{
	Suspect = InSuspect;
	bSpecialUnit = bInSpecialUnit;
	CuffedAtS = -1.0;
	if (InSuspect)
	{
		// Dispatch passes on where the crime was called in; after that the unit only knows what it sees.
		LastKnownLocation = InSuspect->GetActorLocation();
		LastBusyS = GetWorld()->GetTimeSeconds();
	}
}

void ADabdabaPoliceAIController::ClearSuspect()
{
	Suspect.Reset();
	bSeesSuspect = false;
	CuffedAtS = -1.0;
	StopMovement();
	if (UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(GetPawn()))
	{
		Combat->Holster();
	}
}

double ADabdabaPoliceAIController::GetIdleSeconds() const
{
	return Suspect.IsValid() ? 0.0 : GetWorld()->GetTimeSeconds() - LastBusyS;
}

void ADabdabaPoliceAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	KnowledgeAccumulator += DeltaSeconds;
	if (KnowledgeAccumulator >= KnowledgeIntervalS)
	{
		KnowledgeAccumulator = 0.0;
		UpdateKnowledge();
	}
}

void ADabdabaPoliceAIController::UpdateKnowledge()
{
	const ADabdabaCharacter* Target = Suspect.Get();
	bSeesSuspect = false;
	if (!Target || !GetPawn())
	{
		return;
	}
	LastBusyS = GetWorld()->GetTimeSeconds();
	const float SightCm = FDabdabaTuning::Get(this, TEXT("law.police_sight_m")) * 100.f;
	const FVector From = DabdabaGameplay::EyeLocation(GetPawn());
	const FVector To = DabdabaGameplay::EyeLocation(Target);
	// The suspect's own vehicle does not hide them: it is what the officer is looking at.
	const AActor* Ignore = Target->GetCurrentVehicle() ? Target->GetCurrentVehicle() : static_cast<const AActor*>(Target);
	if (FVector::DistSquared(From, To) <= FMath::Square(SightCm) && DabdabaGameplay::HasLineOfSight(GetWorld(), From, To, GetPawn(), Ignore))
	{
		bSeesSuspect = true;
		LastKnownLocation = Target->GetActorLocation();
	}
}

int32 ADabdabaPoliceAIController::GetSuspectFirLevel() const
{
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	return Law && Suspect.IsValid() ? Law->GetFirLevel(Suspect.Get()) : 0;
}

float ADabdabaPoliceAIController::GetSuspectDistance() const
{
	return Suspect.IsValid() && GetPawn() ? FVector::Dist(GetPawn()->GetActorLocation(), Suspect->GetActorLocation()) : UE_BIG_NUMBER;
}

bool ADabdabaPoliceAIController::IsDriving() const
{
	return GetPawn() && GetPawn()->IsA<AWheeledVehiclePawn>();
}

bool ADabdabaPoliceAIController::IsSuspectDriving() const
{
	return Suspect.IsValid() && Suspect->GetCurrentVehicle() != nullptr;
}

bool ADabdabaPoliceAIController::MayUseForce() const
{
	const ADabdabaCharacter* Target = Suspect.Get();
	const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Target);
	if (!Target || Target->IsDowned() || !bSeesSuspect || (Arrest && (Arrest->IsHandsUp() || Arrest->IsCuffed())))
	{
		return false;
	}
	const UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(Target);
	return (Combat && Combat->HasFirearmDrawn()) || GetSuspectFirLevel() >= 4;
}

bool ADabdabaPoliceAIController::ShouldYieldToPlayerOfficer() const
{
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	bool bNear = false;
	if (Law && Suspect.IsValid())
	{
		const double RangeSq = FMath::Square(FDabdabaTuning::Get(this, TEXT("law.npc_arrest_yield_m")) * 100.0);
		for (const APawn* Officer : Law->GetOnDutyPoliceOfficers())
		{
			bNear |= Officer && Officer != Suspect.Get() && FVector::DistSquared(Officer->GetActorLocation(), Suspect->GetActorLocation()) <= RangeSq;
		}
	}
	return dabdaba::rules::NpcYieldsArrest(bNear);
}

// ---------------------------------------------------------------- Actions

bool ADabdabaPoliceAIController::MoveNear(const FVector& Location, float RadiusCm)
{
	if (!GetPawn())
	{
		return false;
	}
	if (FVector::DistSquared(GetPawn()->GetActorLocation(), Location) <= FMath::Square(RadiusCm))
	{
		return true;
	}
	const UPathFollowingComponent* Following = GetPathFollowingComponent();
	const bool bMoving = Following && Following->GetStatus() == EPathFollowingStatus::Moving;
	// Ask for a new path only when standing still or when the goal moved, not on every tick.
	if (!bMoving || FVector::DistSquared(GetImmediateMoveDestination(), Location) > FMath::Square(RadiusCm + 300.f))
	{
		if (GetWorld()->GetTimeSeconds() >= NextPathS)
		{
			NextPathS = GetWorld()->GetTimeSeconds() + 0.5;
			MoveToLocation(Location, RadiusCm * 0.5f);
		}
	}
	return false;
}

bool ADabdabaPoliceAIController::StepPatrol()
{
	if (IsDriving())
	{
		HoldPosition(); // a jeep waits where it is until dispatch needs it
		return false;
	}
	const ADabdabaPatrolRoute* Route = PatrolRoute.Get();
	if (Route && Route->GetPointCount() > 0)
	{
		if (MoveNear(Route->GetPoint(PatrolIndex), 150.f))
		{
			PatrolIndex = (PatrolIndex + 1) % Route->GetPointCount();
		}
		return false;
	}
	const UPathFollowingComponent* Following = GetPathFollowingComponent();
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Wander;
	if (Navigation && Following && Following->GetStatus() == EPathFollowingStatus::Idle && GetPawn() && GetWorld()->GetTimeSeconds() >= NextPathS
		&& Navigation->GetRandomReachablePointInRadius(GetPawn()->GetActorLocation(), 2000.f, Wander))
	{
		NextPathS = GetWorld()->GetTimeSeconds() + 5.0;
		MoveToLocation(Wander.Location, 100.f);
	}
	return false;
}

bool ADabdabaPoliceAIController::StepRespond()
{
	return MoveNear(LastKnownLocation, 200.f);
}

bool ADabdabaPoliceAIController::StepPursueOnFoot()
{
	if (!Suspect.IsValid())
	{
		return true;
	}
	const float Reach = FDabdabaTuning::Get(this, TEXT("law.cuff_range_cm")) * 0.75f;
	return MoveNear(bSeesSuspect ? Suspect->GetActorLocation() : LastKnownLocation, Reach) && GetSuspectDistance() <= Reach + 1.f;
}

FVector ADabdabaPoliceAIController::NextDrivePoint(const FVector& Goal)
{
	const FVector Here = GetPawn()->GetActorLocation();
	const double Now = GetWorld()->GetTimeSeconds();
	constexpr double LookAheadCm = 1200.0;
	if (Now < NextPathS && FVector::DistSquared2D(Here, DrivePoint) > FMath::Square(LookAheadCm * 0.5))
	{
		return DrivePoint;
	}
	NextPathS = Now + 1.0;
	DrivePoint = Goal;
	if (const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Here, Goal, GetPawn()))
	{
		for (const FVector& Point : Path->PathPoints)
		{
			if (FVector::DistSquared2D(Here, Point) > FMath::Square(LookAheadCm))
			{
				DrivePoint = Point;
				break;
			}
		}
	}
	return DrivePoint;
}

void ADabdabaPoliceAIController::ApplyDrive(double Throttle, double Steering, double Brake) const
{
	const AWheeledVehiclePawn* Vehicle = Cast<AWheeledVehiclePawn>(GetPawn());
	if (UChaosVehicleMovementComponent* Movement = Vehicle ? Vehicle->GetVehicleMovementComponent() : nullptr)
	{
		Movement->SetThrottleInput(static_cast<float>(Throttle));
		Movement->SetSteeringInput(static_cast<float>(Steering));
		Movement->SetBrakeInput(static_cast<float>(Brake));
	}
}

bool ADabdabaPoliceAIController::StepPursueInVehicle()
{
	if (!IsDriving() || !Suspect.IsValid())
	{
		return true;
	}
	const FVector Here = GetPawn()->GetActorLocation();
	const FVector Goal = bSeesSuspect ? Suspect->GetActorLocation() : LastKnownLocation;
	const double SpeedKmh = GetPawn()->GetVelocity().Size() * 0.036;
	const double GoalDistanceM = FVector::Dist2D(Here, Goal) / 100.0;
	const double SuspectSpeedKmh = (Suspect->GetCurrentVehicle() ? Suspect->GetCurrentVehicle()->GetVelocity() : Suspect->GetVelocity()).Size() * 0.036;
	if (GoalDistanceM <= FDabdabaTuning::Get(this, TEXT("law.vehicle_dismount_m")) && SuspectSpeedKmh <= DismountSpeedKmh)
	{
		ApplyDrive(0.0, 0.0, 1.0);
		return SpeedKmh <= DismountSpeedKmh;
	}
	const FVector Next = NextDrivePoint(Goal);
	dabdaba::rules::FPursuitInput Input;
	Input.HeadingYawDeg = GetPawn()->GetActorRotation().Yaw;
	Input.X = Here.X / 100.0;
	Input.Y = Here.Y / 100.0;
	Input.TargetX = Next.X / 100.0;
	Input.TargetY = Next.Y / 100.0;
	Input.SpeedKmh = SpeedKmh;
	// Only the last leg slows down behind the suspect; a path corner on the way is not something to stop at.
	Input.FollowDistanceM = Next.Equals(Goal, 1.0) ? Input.FollowDistanceM : 0.0;
	const dabdaba::rules::FDriveInputs Drive = dabdaba::rules::ComputePursuitInputs(Input);
	ApplyDrive(Drive.Throttle, Drive.Steering, Drive.Brake);
	return false;
}

bool ADabdabaPoliceAIController::Dismount()
{
	UDabdabaPoliceDispatchSubsystem* Dispatch = GetWorld()->GetSubsystem<UDabdabaPoliceDispatchSubsystem>();
	APawn* Vehicle = GetPawn();
	if (!Dispatch || !IsDriving())
	{
		return false;
	}
	// Side of the driver's door: the right, as India drives on the left.
	const FVector Door = Vehicle->GetActorLocation() + Vehicle->GetActorRightVector() * 200.0;
	APawn* Officer = Dispatch->SpawnOfficerBody(Door, Vehicle->GetActorRotation(), bSpecialUnit);
	if (!Officer)
	{
		return false;
	}
	ApplyDrive(0.0, 0.0, 1.0);
	UnPossess();
	Dispatch->ScheduleRemoval(Vehicle);
	Possess(Officer);
	return true;
}

bool ADabdabaPoliceAIController::StepArrest()
{
	ADabdabaCharacter* Target = Suspect.Get();
	UDabdabaArrestComponent* Mine = UDabdabaArrestComponent::Get(GetPawn());
	const UDabdabaArrestComponent* Theirs = UDabdabaArrestComponent::Get(Target);
	if (!Target || !Mine || !Theirs || Theirs->IsJailed())
	{
		return true;
	}
	if (ShouldYieldToPlayerOfficer())
	{
		CuffedAtS = -1.0;
		HoldPosition();
		return false; // stands by; takes over again if the player leaves
	}
	if (!Theirs->IsCuffed())
	{
		CuffedAtS = -1.0;
		// Repeated requests answer Busy while the cuffs go on, so asking on every tick is safe.
		Mine->AuthorityStartCuff(Target);
		return false;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (CuffedAtS < 0.0)
	{
		CuffedAtS = Now;
		HoldPosition();
		return false;
	}
	// NPCs do not walk a suspect across the city: the van comes, which leaves a short moment for friends or a player
	// officer to step in.
	if (Now - CuffedAtS < FDabdabaTuning::Get(this, TEXT("law.npc_transport_s")))
	{
		return false;
	}
	if (UDabdabaJailSubsystem* Jail = GetWorld()->GetSubsystem<UDabdabaJailSubsystem>())
	{
		Jail->BookSuspect(Target, GetPawn());
	}
	ClearSuspect();
	return true;
}

void ADabdabaPoliceAIController::StepEngage()
{
	UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(GetPawn());
	if (!Combat || !Suspect.IsValid() || !MayUseForce())
	{
		return;
	}
	const float RangeCm = FDabdabaTuning::Get(this, TEXT("law.npc_engage_range_m")) * 100.f;
	if (GetSuspectDistance() > RangeCm)
	{
		MoveNear(LastKnownLocation, RangeCm * 0.8f);
		return;
	}
	HoldPosition();
	const FName Weapon = bSpecialUnit ? PoliceCarbine : PolicePistol;
	if (Combat->GetEquippedWeapon() != Weapon || !Combat->IsDrawn())
	{
		Combat->AuthorityDraw(Weapon);
		return;
	}
	SetFocus(Suspect.Get());
	// The combat component enforces draw time, fire rate and reloads, the same as for players.
	Combat->AuthorityFireAt(Suspect->GetActorLocation(), FDabdabaTuning::Get(this, TEXT("law.npc_inaccuracy_deg")));
}

void ADabdabaPoliceAIController::HoldPosition()
{
	if (IsDriving())
	{
		ApplyDrive(0.0, 0.0, 1.0);
	}
	else
	{
		StopMovement();
	}
}
