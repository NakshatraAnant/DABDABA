// Copyright [Working title]. All rights reserved.

#include "Law/AI/BharatPoliceDispatchSubsystem.h"

#include "Character/BharatCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Law/AI/BharatPatrolRoute.h"
#include "Law/AI/BharatPoliceAIController.h"
#include "Law/BharatArrestComponent.h"
#include "Law/BharatFactionComponent.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatLawSettings.h"
#include "Law/BharatLawSubsystem.h"
#include "Law/BharatLawTypes.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "World/BharatRoadGraphSubsystem.h"

#define LOCTEXT_NAMESPACE "BharatDispatch"

bool UBharatPoliceDispatchSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBharatPoliceDispatchSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client)
	{
		const float Interval = FMath::Max(0.5f, FBharatTuning::Get(this, TEXT("law.dispatch_interval_s")));
		InWorld.GetTimerManager().SetTimer(DispatchTimer, FTimerDelegate::CreateUObject(this, &UBharatPoliceDispatchSubsystem::RunDispatch), Interval, true);
	}
}

void UBharatPoliceDispatchSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DispatchTimer);
	}
	Units.Reset();
	Patrols.Reset();
	Super::Deinitialize();
}

void UBharatPoliceDispatchSubsystem::RegisterUnit(ABharatPoliceAIController* Unit)
{
	Units.AddUnique(Unit);
}

void UBharatPoliceDispatchSubsystem::RegisterRoute(ABharatPatrolRoute* Route)
{
	Patrols.Add({Route, nullptr});
}

void UBharatPoliceDispatchSubsystem::UnregisterRoute(ABharatPatrolRoute* Route)
{
	Patrols.RemoveAll([Route](const FPatrol& Patrol) { return Patrol.Route.Get() == Route; });
}

int32 UBharatPoliceDispatchSubsystem::GetUnitCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<ABharatPoliceAIController>& Unit : Units)
	{
		Count += Unit.IsValid() ? 1 : 0;
	}
	return Count;
}

int32 UBharatPoliceDispatchSubsystem::GetAssignedUnits(const ABharatCharacter* Suspect) const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<ABharatPoliceAIController>& Unit : Units)
	{
		Count += Suspect && Unit.IsValid() && Unit->GetSuspect() == Suspect ? 1 : 0;
	}
	return Count;
}

int32 UBharatPoliceDispatchSubsystem::GetWantedUnits(int32 FirLevel) const
{
	const UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	const bharat::rules::FFirLevelTable Table = BharatLaw::BuildFirTable(this);
	const bharat::rules::FFirLevelRule* Rule = bharat::rules::FindFirLevel(Table, FirLevel);
	return Rule && Law ? bharat::rules::NpcUnitsToDispatch(*Rule, Law->GetOnDutyPoliceCount(), FBharatTuning::GetInt(this, TEXT("law.player_police_per_npc_unit"))) : 0;
}

void UBharatPoliceDispatchSubsystem::RunDispatch()
{
	UWorld* World = GetWorld();
	const UBharatLawSubsystem* Law = World->GetSubsystem<UBharatLawSubsystem>();
	if (!Law || !Law->IsCityLawActive())
	{
		return; // no police in a flashback battle
	}
	const TArray<TWeakObjectPtr<ABharatPoliceAIController>> Before = Units;
	for (const TWeakObjectPtr<ABharatPoliceAIController>& Unit : Before)
	{
		APawn* Body = Unit.IsValid() ? Unit->GetPawn() : nullptr;
		const ABharatCharacter* Officer = Cast<ABharatCharacter>(Body);
		if (Unit.IsValid() && (!Body || (Officer && Officer->IsDowned())))
		{
			// A fallen officer stays for a while as part of the scene, but no longer counts as a unit.
			Unit->UnPossess();
			if (Body)
			{
				ScheduleRemoval(Body);
			}
			Unit->Destroy();
		}
	}
	Units.RemoveAll([](const TWeakObjectPtr<ABharatPoliceAIController>& Unit) { return !Unit.IsValid(); });
	for (const TWeakObjectPtr<ABharatPoliceAIController>& Unit : Units)
	{
		const ABharatCharacter* Suspect = Unit->GetSuspect();
		const UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(Suspect);
		if (Suspect && (Law->GetFirLevel(Suspect) <= 0 || (Arrest && Arrest->IsJailed())))
		{
			Unit->ClearSuspect();
		}
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Player = It->Get();
		ABharatCharacter* Character = Player ? BharatGameplay::GetCharacterFrom(Player->GetPawn()) : nullptr;
		const int32 Level = Character ? Law->GetFirLevel(Character) : 0;
		const UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(Character);
		if (Level > 0 && !(Arrest && Arrest->IsJailed()))
		{
			ServeSuspect(Character, Level);
		}
	}
	UpdatePatrols();
	DespawnIdle();
}

void UBharatPoliceDispatchSubsystem::ServeSuspect(ABharatCharacter* Suspect, int32 Level)
{
	const bharat::rules::FFirLevelTable Table = BharatLaw::BuildFirTable(this);
	const bharat::rules::FFirLevelRule* Rule = bharat::rules::FindFirLevel(Table, Level);
	if (!Rule)
	{
		return;
	}
	const int32 Missing = GetWantedUnits(Level) - GetAssignedUnits(Suspect);
	const bool bSpecial = Level >= 4;
	// One unit per round: they arrive one after another instead of appearing as a crowd.
	if (Missing > 0)
	{
		ABharatPoliceAIController* Unit = bSpecial ? nullptr : FindIdleUnit(Suspect->GetActorLocation());
		if (!Unit && GetUnitCount() < FBharatTuning::GetInt(this, TEXT("law.npc_police_max")))
		{
			Unit = SpawnUnit(Suspect->GetActorLocation(), bSpecial, Suspect->GetCurrentVehicle() != nullptr);
		}
		if (Unit)
		{
			Unit->AssignSuspect(Suspect, bSpecial);
		}
	}
	if (Rule->bRoadblocks && Suspect->GetCurrentVehicle())
	{
		PlaceRoadblock(Suspect);
	}
}

ABharatPoliceAIController* UBharatPoliceDispatchSubsystem::FindIdleUnit(const FVector& Near) const
{
	ABharatPoliceAIController* Best = nullptr;
	double BestSq = FMath::Square(FBharatTuning::Get(this, TEXT("law.npc_reuse_m")) * 100.0);
	for (const TWeakObjectPtr<ABharatPoliceAIController>& Unit : Units)
	{
		if (Unit.IsValid() && Unit->GetPawn() && !Unit->GetSuspect())
		{
			const double DistanceSq = FVector::DistSquared(Unit->GetPawn()->GetActorLocation(), Near);
			if (DistanceSq < BestSq)
			{
				BestSq = DistanceSq;
				Best = Unit.Get();
			}
		}
	}
	return Best;
}

bool UBharatPoliceDispatchSubsystem::FindSpawnPoint(const FVector& Near, FVector& OutLocation) const
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation)
	{
		return false;
	}
	const double Distance = FBharatTuning::Get(this, TEXT("law.npc_spawn_distance_m")) * 100.0;
	bool bFound = false;
	for (int32 Attempt = 0; Attempt < 8; ++Attempt)
	{
		const FVector Wanted = Near + FRotator(0.0, FMath::FRandRange(0.0, 360.0), 0.0).Vector() * Distance;
		FNavLocation OnNav;
		if (!Navigation->ProjectPointToNavigation(Wanted, OnNav, FVector(1000.0, 1000.0, 2000.0)))
		{
			continue;
		}
		OutLocation = OnNav.Location + FVector(0.0, 0.0, 100.0);
		bFound = true;
		// Prefer a spot the suspect cannot see, so units come around a corner; the last resort is any valid spot.
		if (!BharatGameplay::HasLineOfSight(GetWorld(), Near + FVector(0.0, 0.0, 150.0), OutLocation, nullptr, nullptr))
		{
			break;
		}
	}
	return bFound;
}

APawn* UBharatPoliceDispatchSubsystem::SpawnOfficerBody(const FVector& Location, const FRotator& Rotation, bool bSpecial)
{
	const UBharatLawSettings* Settings = GetDefault<UBharatLawSettings>();
	UClass* Class = bSpecial ? Settings->NpcSpecialUnitClass.LoadSynchronous() : nullptr;
	Class = Class ? Class : Settings->NpcPoliceClass.LoadSynchronous();
	if (!Class)
	{
		UE_CLOG(!bLoggedMissingClass, LogBharatLaw, Warning, TEXT("No NpcPoliceClass in Project Settings > Game > Bharat Law: NPC police are off"));
		bLoggedMissingClass = true;
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	return GetWorld()->SpawnActor<APawn>(Class, Location, FRotator(0.0, Rotation.Yaw, 0.0), Params);
}

ABharatPoliceAIController* UBharatPoliceDispatchSubsystem::SpawnUnit(const FVector& Near, bool bSpecial, bool bInVehicle)
{
	FVector Location;
	if (!FindSpawnPoint(Near, Location))
	{
		return nullptr;
	}
	const FRotator Facing = (Near - Location).Rotation();
	APawn* Body = nullptr;
	UClass* VehicleClass = bInVehicle ? GetDefault<UBharatLawSettings>()->NpcPoliceVehicleClass.LoadSynchronous() : nullptr;
	UClass* ControllerClass = ABharatPoliceAIController::StaticClass();
	if (VehicleClass)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
		Body = GetWorld()->SpawnActor<APawn>(VehicleClass, Location, FRotator(0.0, Facing.Yaw, 0.0), Params);
	}
	if (!Body)
	{
		Body = SpawnOfficerBody(Location, Facing, bSpecial);
	}
	if (!Body)
	{
		return nullptr;
	}
	// The officer Blueprint names the controller Blueprint, which holds the State Tree; a jeep uses the same one.
	const UClass* OfficerClass = GetDefault<UBharatLawSettings>()->NpcPoliceClass.LoadSynchronous();
	const APawn* OfficerDefaults = OfficerClass ? OfficerClass->GetDefaultObject<APawn>() : nullptr;
	if (OfficerDefaults && OfficerDefaults->AIControllerClass && OfficerDefaults->AIControllerClass->IsChildOf<ABharatPoliceAIController>())
	{
		ControllerClass = OfficerDefaults->AIControllerClass;
	}
	if (AController* Auto = Body->GetController())
	{
		Auto->UnPossess();
		Auto->Destroy();
	}
	ABharatPoliceAIController* Unit = GetWorld()->SpawnActor<ABharatPoliceAIController>(ControllerClass, Location, Facing);
	if (!Unit)
	{
		Body->Destroy();
		return nullptr;
	}
	Unit->SetResponseUnit(true);
	Unit->AssignSuspect(nullptr, bSpecial); // before possession, so the special unit gets its carbine
	Unit->Possess(Body);
	return Unit;
}

void UBharatPoliceDispatchSubsystem::ScheduleRemoval(APawn* Body) const
{
	Body->SetLifeSpan(FMath::Max(1.f, FBharatTuning::Get(this, TEXT("law.npc_despawn_s"))));
}

void UBharatPoliceDispatchSubsystem::PlaceRoadblock(const ABharatCharacter* Suspect)
{
	const double Now = GetWorld()->GetTimeSeconds();
	double& Next = NextRoadblockS.FindOrAdd(Suspect, 0.0);
	const AActor* Vehicle = Suspect->GetCurrentVehicle();
	const FVector Velocity = Vehicle->GetVelocity() / 100.0;
	UClass* Class = GetDefault<UBharatLawSettings>()->RoadblockClass.LoadSynchronous();
	if (Now < Next || !Class || Velocity.Size2D() < 5.0)
	{
		return; // no point in blocking the road for a parked car
	}
	const FVector Here = Vehicle->GetActorLocation();
	double X = 0.0;
	double Y = 0.0;
	bharat::rules::RoadblockPoint(Here.X / 100.0, Here.Y / 100.0, Velocity.X, Velocity.Y, FBharatTuning::Get(this, TEXT("law.roadblock_lead_s")),
		FBharatTuning::Get(this, TEXT("law.roadblock_min_ahead_m")), X, Y);
	UBharatRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>();
	const FBharatLaneHit Hit = Roads ? Roads->FindNearestLane(FVector(X * 100.0, Y * 100.0, Here.Z), 5000.f) : FBharatLaneHit();
	if (!Hit.IsValid())
	{
		return;
	}
	FVector Location;
	FVector Direction;
	Hit.Lane->Line.Sample(Hit.DistanceAlong, Location, Direction);
	// Barriers stand across the road, so the actor's forward axis follows the lane.
	if (AActor* Block = GetWorld()->SpawnActor<ABharatRoadblock>(Class, Location, FRotator(0.0, Direction.Rotation().Yaw, 0.0)))
	{
		const float Lifetime = FBharatTuning::Get(this, TEXT("law.roadblock_lifetime_s"));
		Block->SetLifeSpan(Lifetime);
		Next = Now + Lifetime;
	}
}

bool UBharatPoliceDispatchSubsystem::IsPlayerNear(const FVector& Location, float RangeCm) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APawn* Pawn = It->Get() ? It->Get()->GetPawn() : nullptr;
		if (Pawn && FVector::DistSquared(Pawn->GetActorLocation(), Location) <= FMath::Square(RangeCm))
		{
			return true;
		}
	}
	return false;
}

void UBharatPoliceDispatchSubsystem::UpdatePatrols()
{
	const float ActiveCm = FBharatTuning::Get(this, TEXT("law.patrol_active_m")) * 100.f;
	// Patrols may use half of the budget: the other half stays free for a chase.
	const int32 PatrolMax = FBharatTuning::GetInt(this, TEXT("law.npc_police_max")) / 2;
	for (FPatrol& Patrol : Patrols)
	{
		if (!Patrol.Route.IsValid() || Patrol.Officer.IsValid() || GetUnitCount() >= PatrolMax)
		{
			continue;
		}
		const FVector Start = Patrol.Route->GetPoint(0);
		if (!IsPlayerNear(Start, ActiveCm))
		{
			continue;
		}
		APawn* Body = SpawnOfficerBody(Start + FVector(0.0, 0.0, 100.0), Patrol.Route->GetActorRotation(), false);
		if (!Body)
		{
			continue;
		}
		if (!Body->GetController())
		{
			Body->SpawnDefaultController();
		}
		Patrol.Officer = Cast<ABharatPoliceAIController>(Body->GetController());
		if (Patrol.Officer.IsValid())
		{
			Patrol.Officer->SetPatrolRoute(Patrol.Route.Get());
		}
		else
		{
			UE_LOG(LogBharatLaw, Warning, TEXT("%s needs an ABharatPoliceAIController child as its AI Controller Class"), *Body->GetName());
			Body->Destroy();
		}
	}
}

void UBharatPoliceDispatchSubsystem::DespawnIdle()
{
	const double IdleLimit = FBharatTuning::Get(this, TEXT("law.npc_despawn_s"));
	const float ActiveCm = FBharatTuning::Get(this, TEXT("law.patrol_active_m")) * 100.f;
	const TArray<TWeakObjectPtr<ABharatPoliceAIController>> Current = Units;
	for (const TWeakObjectPtr<ABharatPoliceAIController>& Unit : Current)
	{
		if (!Unit.IsValid() || Unit->GetIdleSeconds() < IdleLimit)
		{
			continue;
		}
		// Patrols stay while somebody can meet them, with some slack so they do not flicker at the edge.
		if (Unit->IsResponseUnit() || !Unit->GetPawn() || !IsPlayerNear(Unit->GetPawn()->GetActorLocation(), ActiveCm * 1.25f))
		{
			DestroyUnit(Unit.Get());
		}
	}
}

void UBharatPoliceDispatchSubsystem::DestroyUnit(ABharatPoliceAIController* Unit) const
{
	APawn* Body = Unit->GetPawn();
	Unit->UnPossess();
	if (Body)
	{
		Body->Destroy();
	}
	Unit->Destroy();
}

bool UBharatPoliceDispatchSubsystem::CallSpecialUnit(UBharatFactionComponent* Caller, ABharatCharacter* Suspect, FText& OutReason)
{
	const UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	const int32 Level = Law && Suspect ? Law->GetFirLevel(Suspect) : 0;
	const bharat::rules::FFirLevelTable Table = BharatLaw::BuildFirTable(this);
	const bharat::rules::FFirLevelRule* Rule = bharat::rules::FindFirLevel(Table, Level);
	if (!Caller || !Caller->IsPoliceOnDuty())
	{
		OutReason = LOCTEXT("NotPolice", "Only on-duty police can call the special unit.");
		return false;
	}
	if (!Rule || Rule->SpecialUnitMinRank <= 0)
	{
		OutReason = LOCTEXT("LevelTooLow", "The special unit only comes for FIR level 4 and above.");
		return false;
	}
	if (Caller->GetRank() < Rule->SpecialUnitMinRank)
	{
		OutReason = FText::Format(LOCTEXT("RankTooLow", "You need rank {0} to call the special unit."), Rule->SpecialUnitMinRank);
		return false;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextSpecialUnitS)
	{
		OutReason = LOCTEXT("OnTheWay", "The special unit was called a moment ago.");
		return false;
	}
	int32 Sent = 0;
	const int32 Officers = FBharatTuning::GetInt(this, TEXT("law.special_unit_officers"));
	const int32 Cap = FBharatTuning::GetInt(this, TEXT("law.npc_police_max"));
	for (int32 Index = 0; Index < Officers && GetUnitCount() < Cap; ++Index)
	{
		if (ABharatPoliceAIController* Unit = SpawnUnit(Suspect->GetActorLocation(), true, Suspect->GetCurrentVehicle() != nullptr))
		{
			Unit->AssignSuspect(Suspect, true);
			++Sent;
		}
	}
	if (Sent == 0)
	{
		OutReason = LOCTEXT("NoneFree", "No special unit is free right now.");
		return false;
	}
	NextSpecialUnitS = Now + FBharatTuning::Get(this, TEXT("law.special_unit_cooldown_s"));
	OutReason = LOCTEXT("Sent", "Special unit on the way.");
	return true;
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatPoliceDispatchCommand(
	TEXT("Bharat.Police.Dispatch"),
	TEXT("Bharat.Police.Dispatch: runs one dispatch round and prints the NPC units and their suspects (server)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		UBharatPoliceDispatchSubsystem* Dispatch = World ? World->GetSubsystem<UBharatPoliceDispatchSubsystem>() : nullptr;
		if (!Dispatch || World->GetNetMode() == NM_Client)
		{
			return;
		}
		Dispatch->RunDispatch();
		UE_LOG(LogBharatLaw, Display, TEXT("NPC police units: %d"), Dispatch->GetUnitCount());
		for (TActorIterator<ABharatPoliceAIController> It(World); It; ++It)
		{
			UE_LOG(LogBharatLaw, Display, TEXT("  %s -> %s, driving %d, sees %d"), *It->GetName(), *GetNameSafe(It->GetSuspect()), It->IsDriving() ? 1 : 0, It->CanSeeSuspect() ? 1 : 0);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
