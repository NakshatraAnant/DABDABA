// Copyright DABDABA. All rights reserved.

#include "Law/AI/DabdabaPoliceDispatchSubsystem.h"

#include "Character/DabdabaCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Law/AI/DabdabaPatrolRoute.h"
#include "Law/AI/DabdabaPoliceAIController.h"
#include "Law/DabdabaArrestComponent.h"
#include "Law/DabdabaFactionComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawSettings.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Law/DabdabaLawTypes.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "World/DabdabaRoadGraphSubsystem.h"

#define LOCTEXT_NAMESPACE "DabdabaDispatch"

bool UDabdabaPoliceDispatchSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDabdabaPoliceDispatchSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client)
	{
		const float Interval = FMath::Max(0.5f, FDabdabaTuning::Get(this, TEXT("law.dispatch_interval_s")));
		InWorld.GetTimerManager().SetTimer(DispatchTimer, FTimerDelegate::CreateUObject(this, &UDabdabaPoliceDispatchSubsystem::RunDispatch), Interval, true);
	}
}

void UDabdabaPoliceDispatchSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DispatchTimer);
	}
	Units.Reset();
	Patrols.Reset();
	Super::Deinitialize();
}

void UDabdabaPoliceDispatchSubsystem::RegisterUnit(ADabdabaPoliceAIController* Unit)
{
	Units.AddUnique(Unit);
}

void UDabdabaPoliceDispatchSubsystem::RegisterRoute(ADabdabaPatrolRoute* Route)
{
	Patrols.Add({Route, nullptr});
}

void UDabdabaPoliceDispatchSubsystem::UnregisterRoute(ADabdabaPatrolRoute* Route)
{
	Patrols.RemoveAll([Route](const FPatrol& Patrol) { return Patrol.Route.Get() == Route; });
}

int32 UDabdabaPoliceDispatchSubsystem::GetUnitCount() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<ADabdabaPoliceAIController>& Unit : Units)
	{
		Count += Unit.IsValid() ? 1 : 0;
	}
	return Count;
}

int32 UDabdabaPoliceDispatchSubsystem::GetAssignedUnits(const ADabdabaCharacter* Suspect) const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<ADabdabaPoliceAIController>& Unit : Units)
	{
		Count += Suspect && Unit.IsValid() && Unit->GetSuspect() == Suspect ? 1 : 0;
	}
	return Count;
}

int32 UDabdabaPoliceDispatchSubsystem::GetWantedUnits(int32 FirLevel) const
{
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	const dabdaba::rules::FFirLevelTable Table = DabdabaLaw::BuildFirTable(this);
	const dabdaba::rules::FFirLevelRule* Rule = dabdaba::rules::FindFirLevel(Table, FirLevel);
	return Rule && Law ? dabdaba::rules::NpcUnitsToDispatch(*Rule, Law->GetOnDutyPoliceCount(), FDabdabaTuning::GetInt(this, TEXT("law.player_police_per_npc_unit"))) : 0;
}

void UDabdabaPoliceDispatchSubsystem::RunDispatch()
{
	UWorld* World = GetWorld();
	const UDabdabaLawSubsystem* Law = World->GetSubsystem<UDabdabaLawSubsystem>();
	if (!Law || !Law->IsCityLawActive())
	{
		return; // no police in a flashback battle
	}
	const TArray<TWeakObjectPtr<ADabdabaPoliceAIController>> Before = Units;
	for (const TWeakObjectPtr<ADabdabaPoliceAIController>& Unit : Before)
	{
		APawn* Body = Unit.IsValid() ? Unit->GetPawn() : nullptr;
		const ADabdabaCharacter* Officer = Cast<ADabdabaCharacter>(Body);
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
	Units.RemoveAll([](const TWeakObjectPtr<ADabdabaPoliceAIController>& Unit) { return !Unit.IsValid(); });
	for (const TWeakObjectPtr<ADabdabaPoliceAIController>& Unit : Units)
	{
		const ADabdabaCharacter* Suspect = Unit->GetSuspect();
		const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Suspect);
		if (Suspect && (Law->GetFirLevel(Suspect) <= 0 || (Arrest && Arrest->IsJailed())))
		{
			Unit->ClearSuspect();
		}
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Player = It->Get();
		ADabdabaCharacter* Character = Player ? DabdabaGameplay::GetCharacterFrom(Player->GetPawn()) : nullptr;
		const int32 Level = Character ? Law->GetFirLevel(Character) : 0;
		const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Character);
		if (Level > 0 && !(Arrest && Arrest->IsJailed()))
		{
			ServeSuspect(Character, Level);
		}
	}
	UpdatePatrols();
	DespawnIdle();
}

void UDabdabaPoliceDispatchSubsystem::ServeSuspect(ADabdabaCharacter* Suspect, int32 Level)
{
	const dabdaba::rules::FFirLevelTable Table = DabdabaLaw::BuildFirTable(this);
	const dabdaba::rules::FFirLevelRule* Rule = dabdaba::rules::FindFirLevel(Table, Level);
	if (!Rule)
	{
		return;
	}
	const int32 Missing = GetWantedUnits(Level) - GetAssignedUnits(Suspect);
	const bool bSpecial = Level >= 4;
	// One unit per round: they arrive one after another instead of appearing as a crowd.
	if (Missing > 0)
	{
		ADabdabaPoliceAIController* Unit = bSpecial ? nullptr : FindIdleUnit(Suspect->GetActorLocation());
		if (!Unit && GetUnitCount() < FDabdabaTuning::GetInt(this, TEXT("law.npc_police_max")))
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

ADabdabaPoliceAIController* UDabdabaPoliceDispatchSubsystem::FindIdleUnit(const FVector& Near) const
{
	ADabdabaPoliceAIController* Best = nullptr;
	double BestSq = FMath::Square(FDabdabaTuning::Get(this, TEXT("law.npc_reuse_m")) * 100.0);
	for (const TWeakObjectPtr<ADabdabaPoliceAIController>& Unit : Units)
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

bool UDabdabaPoliceDispatchSubsystem::FindSpawnPoint(const FVector& Near, FVector& OutLocation) const
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation)
	{
		return false;
	}
	const double Distance = FDabdabaTuning::Get(this, TEXT("law.npc_spawn_distance_m")) * 100.0;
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
		if (!DabdabaGameplay::HasLineOfSight(GetWorld(), Near + FVector(0.0, 0.0, 150.0), OutLocation, nullptr, nullptr))
		{
			break;
		}
	}
	return bFound;
}

APawn* UDabdabaPoliceDispatchSubsystem::SpawnOfficerBody(const FVector& Location, const FRotator& Rotation, bool bSpecial)
{
	const UDabdabaLawSettings* Settings = GetDefault<UDabdabaLawSettings>();
	UClass* Class = bSpecial ? Settings->NpcSpecialUnitClass.LoadSynchronous() : nullptr;
	Class = Class ? Class : Settings->NpcPoliceClass.LoadSynchronous();
	if (!Class)
	{
		UE_CLOG(!bLoggedMissingClass, LogDabdabaLaw, Warning, TEXT("No NpcPoliceClass in Project Settings > Game > Dabdaba Law: NPC police are off"));
		bLoggedMissingClass = true;
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
	return GetWorld()->SpawnActor<APawn>(Class, Location, FRotator(0.0, Rotation.Yaw, 0.0), Params);
}

ADabdabaPoliceAIController* UDabdabaPoliceDispatchSubsystem::SpawnUnit(const FVector& Near, bool bSpecial, bool bInVehicle)
{
	FVector Location;
	if (!FindSpawnPoint(Near, Location))
	{
		return nullptr;
	}
	const FRotator Facing = (Near - Location).Rotation();
	APawn* Body = nullptr;
	UClass* VehicleClass = bInVehicle ? GetDefault<UDabdabaLawSettings>()->NpcPoliceVehicleClass.LoadSynchronous() : nullptr;
	UClass* ControllerClass = ADabdabaPoliceAIController::StaticClass();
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
	const UClass* OfficerClass = GetDefault<UDabdabaLawSettings>()->NpcPoliceClass.LoadSynchronous();
	const APawn* OfficerDefaults = OfficerClass ? OfficerClass->GetDefaultObject<APawn>() : nullptr;
	if (OfficerDefaults && OfficerDefaults->AIControllerClass && OfficerDefaults->AIControllerClass->IsChildOf<ADabdabaPoliceAIController>())
	{
		ControllerClass = OfficerDefaults->AIControllerClass;
	}
	if (AController* Auto = Body->GetController())
	{
		Auto->UnPossess();
		Auto->Destroy();
	}
	ADabdabaPoliceAIController* Unit = GetWorld()->SpawnActor<ADabdabaPoliceAIController>(ControllerClass, Location, Facing);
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

void UDabdabaPoliceDispatchSubsystem::ScheduleRemoval(APawn* Body) const
{
	Body->SetLifeSpan(FMath::Max(1.f, FDabdabaTuning::Get(this, TEXT("law.npc_despawn_s"))));
}

void UDabdabaPoliceDispatchSubsystem::PlaceRoadblock(const ADabdabaCharacter* Suspect)
{
	const double Now = GetWorld()->GetTimeSeconds();
	double& Next = NextRoadblockS.FindOrAdd(Suspect, 0.0);
	const AActor* Vehicle = Suspect->GetCurrentVehicle();
	const FVector Velocity = Vehicle->GetVelocity() / 100.0;
	UClass* Class = GetDefault<UDabdabaLawSettings>()->RoadblockClass.LoadSynchronous();
	if (Now < Next || !Class || Velocity.Size2D() < 5.0)
	{
		return; // no point in blocking the road for a parked car
	}
	const FVector Here = Vehicle->GetActorLocation();
	double X = 0.0;
	double Y = 0.0;
	dabdaba::rules::RoadblockPoint(Here.X / 100.0, Here.Y / 100.0, Velocity.X, Velocity.Y, FDabdabaTuning::Get(this, TEXT("law.roadblock_lead_s")),
		FDabdabaTuning::Get(this, TEXT("law.roadblock_min_ahead_m")), X, Y);
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	const FDabdabaLaneHit Hit = Roads ? Roads->FindNearestLane(FVector(X * 100.0, Y * 100.0, Here.Z), 5000.f) : FDabdabaLaneHit();
	if (!Hit.IsValid())
	{
		return;
	}
	FVector Location;
	FVector Direction;
	Hit.Lane->Line.Sample(Hit.DistanceAlong, Location, Direction);
	// Barriers stand across the road, so the actor's forward axis follows the lane.
	if (AActor* Block = GetWorld()->SpawnActor<ADabdabaRoadblock>(Class, Location, FRotator(0.0, Direction.Rotation().Yaw, 0.0)))
	{
		const float Lifetime = FDabdabaTuning::Get(this, TEXT("law.roadblock_lifetime_s"));
		Block->SetLifeSpan(Lifetime);
		Next = Now + Lifetime;
	}
}

bool UDabdabaPoliceDispatchSubsystem::IsPlayerNear(const FVector& Location, float RangeCm) const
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

void UDabdabaPoliceDispatchSubsystem::UpdatePatrols()
{
	const float ActiveCm = FDabdabaTuning::Get(this, TEXT("law.patrol_active_m")) * 100.f;
	// Patrols may use half of the budget: the other half stays free for a chase.
	const int32 PatrolMax = FDabdabaTuning::GetInt(this, TEXT("law.npc_police_max")) / 2;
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
		Patrol.Officer = Cast<ADabdabaPoliceAIController>(Body->GetController());
		if (Patrol.Officer.IsValid())
		{
			Patrol.Officer->SetPatrolRoute(Patrol.Route.Get());
		}
		else
		{
			UE_LOG(LogDabdabaLaw, Warning, TEXT("%s needs an ADabdabaPoliceAIController child as its AI Controller Class"), *Body->GetName());
			Body->Destroy();
		}
	}
}

void UDabdabaPoliceDispatchSubsystem::DespawnIdle()
{
	const double IdleLimit = FDabdabaTuning::Get(this, TEXT("law.npc_despawn_s"));
	const float ActiveCm = FDabdabaTuning::Get(this, TEXT("law.patrol_active_m")) * 100.f;
	const TArray<TWeakObjectPtr<ADabdabaPoliceAIController>> Current = Units;
	for (const TWeakObjectPtr<ADabdabaPoliceAIController>& Unit : Current)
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

void UDabdabaPoliceDispatchSubsystem::DestroyUnit(ADabdabaPoliceAIController* Unit) const
{
	APawn* Body = Unit->GetPawn();
	Unit->UnPossess();
	if (Body)
	{
		Body->Destroy();
	}
	Unit->Destroy();
}

bool UDabdabaPoliceDispatchSubsystem::CallSpecialUnit(UDabdabaFactionComponent* Caller, ADabdabaCharacter* Suspect, FText& OutReason)
{
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	const int32 Level = Law && Suspect ? Law->GetFirLevel(Suspect) : 0;
	const dabdaba::rules::FFirLevelTable Table = DabdabaLaw::BuildFirTable(this);
	const dabdaba::rules::FFirLevelRule* Rule = dabdaba::rules::FindFirLevel(Table, Level);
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
	const int32 Officers = FDabdabaTuning::GetInt(this, TEXT("law.special_unit_officers"));
	const int32 Cap = FDabdabaTuning::GetInt(this, TEXT("law.npc_police_max"));
	for (int32 Index = 0; Index < Officers && GetUnitCount() < Cap; ++Index)
	{
		if (ADabdabaPoliceAIController* Unit = SpawnUnit(Suspect->GetActorLocation(), true, Suspect->GetCurrentVehicle() != nullptr))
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
	NextSpecialUnitS = Now + FDabdabaTuning::Get(this, TEXT("law.special_unit_cooldown_s"));
	OutReason = LOCTEXT("Sent", "Special unit on the way.");
	return true;
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaPoliceDispatchCommand(
	TEXT("Dabdaba.Police.Dispatch"),
	TEXT("Dabdaba.Police.Dispatch: runs one dispatch round and prints the NPC units and their suspects (server)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		UDabdabaPoliceDispatchSubsystem* Dispatch = World ? World->GetSubsystem<UDabdabaPoliceDispatchSubsystem>() : nullptr;
		if (!Dispatch || World->GetNetMode() == NM_Client)
		{
			return;
		}
		Dispatch->RunDispatch();
		UE_LOG(LogDabdabaLaw, Display, TEXT("NPC police units: %d"), Dispatch->GetUnitCount());
		for (TActorIterator<ADabdabaPoliceAIController> It(World); It; ++It)
		{
			UE_LOG(LogDabdabaLaw, Display, TEXT("  %s -> %s, driving %d, sees %d"), *It->GetName(), *GetNameSafe(It->GetSuspect()), It->IsDriving() ? 1 : 0, It->CanSeeSuspect() ? 1 : 0);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
