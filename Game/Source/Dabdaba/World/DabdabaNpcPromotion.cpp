// Copyright DABDABA. All rights reserved.

#include "World/DabdabaNpcPromotion.h"

#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaComponentInjection.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Net/DabdabaPlayerController.h"
#include "Rules/TrafficRules.h"
#include "TimerManager.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "World/DabdabaCrowdPedestrian.h"
#include "World/DabdabaRoadGraphSubsystem.h"

DABDABA_INJECT_COMPONENT(ADabdabaPlayerController, UDabdabaNpcPromotionComponent, EDabdabaInjectWhere::Server);

// ------------------------------------------------------------------------------------------------- component

UDabdabaNpcPromotionComponent::UDabdabaNpcPromotionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDabdabaNpcPromotionComponent::RequestPromotion(const FDabdabaTrafficAgentRef& Ref, EDabdabaPromotionReason Reason, const FTransform& Transform, const FVector& Velocity)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Ref == LastRequested && Now - LastRequestSeconds < 2.0)
	{
		return;
	}
	LastRequested = Ref;
	LastRequestSeconds = Now;
	ServerRequestPromotion(Ref, Reason, Transform.GetLocation(), static_cast<float>(Transform.Rotator().Yaw), Velocity);
}

bool UDabdabaNpcPromotionComponent::ServerRequestPromotion_Validate(FDabdabaTrafficAgentRef Ref, EDabdabaPromotionReason Reason, FVector_NetQuantize10 Location, float YawDegrees, FVector_NetQuantize10 Velocity)
{
	return !Location.ContainsNaN() && !Velocity.ContainsNaN() && FMath::IsFinite(YawDegrees) && Reason <= EDabdabaPromotionReason::Interaction;
}

void UDabdabaNpcPromotionComponent::ServerRequestPromotion_Implementation(FDabdabaTrafficAgentRef Ref, EDabdabaPromotionReason Reason, FVector_NetQuantize10 Location, float YawDegrees, FVector_NetQuantize10 Velocity)
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	UDabdabaNpcPromotionSubsystem* Promotion = GetWorld()->GetSubsystem<UDabdabaNpcPromotionSubsystem>();
	if (!Pawn || !Promotion)
	{
		return;
	}
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	const double Now = GetWorld()->GetTimeSeconds();
	RecentPromotions.RemoveAll([Now](double Time) { return Now - Time > 60.0; });

	const FVector2D Player = FDabdabaWorldStatics::ToMetres2D(Pawn->GetActorLocation());
	const FVector2D Claim = FDabdabaWorldStatics::ToMetres2D(Location);
	dabdaba::rules::FTileCoord Tile;
	Tile.X = Ref.Tile.X;
	Tile.Y = Ref.Tile.Y;
	dabdaba::rules::FPromotionLimits Limits;
	Limits.MaxDistanceFromPlayerM = Settings.PromotionRadiusM;
	Limits.MaxPerMinutePerPlayer = Settings.PromotionPerMinute;
	Limits.MaxAgentsPerTile = Settings.MaxAgentsPerTile;
	const dabdaba::rules::EPromotionCheck Check = dabdaba::rules::CheckPromotion(Player.X, Player.Y, Claim.X, Claim.Y, Tile, Settings.TileSizeM, Ref.Index, RecentPromotions.Num(), Limits);
	const bool bHeightOk = FMath::Abs(Location.Z - Pawn->GetActorLocation().Z) < 1000.0;
	if (Check != dabdaba::rules::EPromotionCheck::Ok || !bHeightOk || !Promotion->IsPlausibleEpoch(Ref.Epoch))
	{
		UE_LOG(LogDabdabaTraffic, Verbose, TEXT("Promotion of %s by %s refused (%d)"), *Ref.ToString(), *GetNameSafe(Controller), static_cast<int32>(Check));
		return;
	}
	if (Promotion->FindPromoted(Ref))
	{
		return;
	}
	RecentPromotions.Add(Now);
	// No NPC drives faster than 80 km/h; a claim above that is clamped, not believed.
	Promotion->Promote(Ref, FTransform(FRotator(0.0, YawDegrees, 0.0), Location), Velocity.GetClampedToMaxSize(80.0 / 3.6 * 100.0));
}

// ------------------------------------------------------------------------------------------------- subsystem

bool UDabdabaNpcPromotionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && World->GetNetMode() != NM_Client;
}

void UDabdabaNpcPromotionSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CleanUpTimer);
	}
	Promoted.Reset();
	Super::Deinitialize();
}

bool UDabdabaNpcPromotionSubsystem::IsPlausibleEpoch(int64 Epoch) const
{
	const UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	if (!Roads)
	{
		return false;
	}
	const int64 Now = dabdaba::rules::TrafficEpoch(static_cast<int64>(Roads->GetServerSecondsPrecise()), FDabdabaWorldStatics::GetSettings(this).EpochSeconds);
	// A tile beside the player keeps its population while the player stays there, so older epochs are possible; an
	// hour back is the limit.
	return Epoch <= Now && Epoch >= Now - 6;
}

AActor* UDabdabaNpcPromotionSubsystem::FindPromoted(const FDabdabaTrafficAgentRef& Ref) const
{
	const FPromotedNpc* Found = Promoted.Find(Ref);
	return Found ? Found->Actor.Get() : nullptr;
}

AActor* UDabdabaNpcPromotionSubsystem::Promote(const FDabdabaTrafficAgentRef& Ref, const FTransform& Transform, const FVector& Velocity)
{
	if (AActor* Existing = FindPromoted(Ref))
	{
		return Existing;
	}
	CleanUp();
	if (Promoted.Num() >= MaxPromoted)
	{
		UE_LOG(LogDabdabaTraffic, Warning, TEXT("Promoted NPC limit (%d) reached; %s stays local"), MaxPromoted, *Ref.ToString());
		return nullptr;
	}
	UWorld* World = GetWorld();
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	AActor* Spawned = nullptr;
	if (Ref.bPedestrian)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		if (ADabdabaCrowdPedestrian* Pedestrian = World->SpawnActor<ADabdabaCrowdPedestrian>(ADabdabaCrowdPedestrian::StaticClass(), Transform, Params))
		{
			Pedestrian->SetReplicates(true);
			Pedestrian->SetPromotedFrom(Ref);
			Spawned = Pedestrian;
		}
	}
	else
	{
		const UGameInstance* GameInstance = World->GetGameInstance();
		const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
		TArray<TPair<FName, float>> Mix;
		if (const UDataTable* Table = Content ? Content->GetTable(DabdabaWorldTables::NpcMix) : nullptr)
		{
			Table->ForeachRow<FDabdabaNpcVehicleMixRow>(TEXT("Mix"), [&Mix](const FName& Row, const FDabdabaNpcVehicleMixRow& Entry) { Mix.Emplace(Row, Entry.Weight); });
		}
		const FName VehicleRow = FDabdabaTrafficPopulation::PickVehicleRow(FDabdabaTrafficPopulation::AgentSeed(Settings, Ref), Mix);
		if (ADabdabaVehiclePawn* Vehicle = ADabdabaVehiclePawn::SpawnVehicle(World, VehicleRow, FString(), Transform))
		{
			Vehicle->SetPromotedFrom(Ref);
			Vehicle->GetMesh()->SetPhysicsLinearVelocity(Velocity);
			Spawned = Vehicle;
		}
	}
	if (Spawned)
	{
		Promoted.Add(Ref, {Spawned, World->GetTimeSeconds() + Settings.PromotedLifetimeS});
		if (!World->GetTimerManager().IsTimerActive(CleanUpTimer))
		{
			World->GetTimerManager().SetTimer(CleanUpTimer, FTimerDelegate::CreateUObject(this, &UDabdabaNpcPromotionSubsystem::CleanUp), 5.f, true);
		}
		UE_LOG(LogDabdabaTraffic, Verbose, TEXT("Promoted %s to %s"), *Ref.ToString(), *Spawned->GetName());
	}
	return Spawned;
}

TArray<APawn*> UDabdabaNpcPromotionSubsystem::PromoteWitnesses(const FVector& Location, float RadiusCm, int32 Max)
{
	TArray<APawn*> Witnesses;
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	if (!Roads || Max <= 0)
	{
		return Witnesses;
	}
	const FDabdabaTrafficSettingsRow& Settings = FDabdabaWorldStatics::GetSettings(this);
	const FIntPoint TileCoord = Roads->TileAt(Location);
	const FDabdabaRoadTile& Tile = Roads->GetTile(TileCoord);
	const int64 Epoch = dabdaba::rules::TrafficEpoch(static_cast<int64>(Roads->GetServerSecondsPrecise()), Settings.EpochSeconds);
	for (int32 Index = 0; Index < Settings.MaxAgentsPerTile && Witnesses.Num() < Max; ++Index)
	{
		FDabdabaTrafficAgentRef Ref;
		Ref.Tile = TileCoord;
		Ref.Epoch = Epoch;
		Ref.Index = Index;
		Ref.bPedestrian = true;
		int32 Path = INDEX_NONE;
		float Distance = 0.f;
		if (!FDabdabaTrafficPopulation::PickFootpathSpawn(FDabdabaTrafficPopulation::AgentSeed(Settings, Ref), 0, Tile, Path, Distance))
		{
			break;
		}
		FVector Point;
		FVector Direction;
		Tile.Footpaths[Path].Line.Sample(Distance, Point, Direction);
		if (FVector::DistSquared2D(Point, Location) > FMath::Square(static_cast<double>(RadiusCm)))
		{
			continue;
		}
		const FTransform Transform((Location - Point).GetSafeNormal2D().Rotation(), Point + FVector(0.0, 0.0, 88.0));
		if (APawn* Pawn = Cast<APawn>(Promote(Ref, Transform, FVector::ZeroVector)))
		{
			Witnesses.Add(Pawn);
		}
	}
	return Witnesses;
}

void UDabdabaNpcPromotionSubsystem::CleanUp()
{
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	for (auto It = Promoted.CreateIterator(); It; ++It)
	{
		AActor* Actor = It->Value.Actor.Get();
		if (!Actor)
		{
			It.RemoveCurrent();
			continue;
		}
		if (Now < It->Value.ExpiresAt)
		{
			continue;
		}
		// Somebody took the car or still stands next to the NPC: keep it.
		const ADabdabaVehiclePawn* Vehicle = Cast<ADabdabaVehiclePawn>(Actor);
		bool bKeep = Vehicle && (Vehicle->GetDriver() || Vehicle->GetPassengers().Num() > 0);
		for (FConstPlayerControllerIterator Player = World->GetPlayerControllerIterator(); Player && !bKeep; ++Player)
		{
			const APawn* Pawn = Player->IsValid() ? (*Player)->GetPawn() : nullptr;
			bKeep = Pawn && FVector::DistSquared(Pawn->GetActorLocation(), Actor->GetActorLocation()) < FMath::Square(3000.0);
		}
		if (!bKeep)
		{
			Actor->Destroy();
			It.RemoveCurrent();
		}
	}
	if (Promoted.Num() == 0)
	{
		World->GetTimerManager().ClearTimer(CleanUpTimer);
	}
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaPromotionCommand(
	TEXT("Dabdaba.Traffic.PromoteWitnesses"),
	TEXT("Server: Dabdaba.Traffic.PromoteWitnesses <x> <y> <z> [count]: spawns networked witnesses near a place (cm)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UDabdabaNpcPromotionSubsystem* Promotion = World ? World->GetSubsystem<UDabdabaNpcPromotionSubsystem>() : nullptr;
		if (!Promotion || Args.Num() < 3)
		{
			UE_LOG(LogDabdabaTraffic, Warning, TEXT("Run on the server with x y z [count]"));
			return;
		}
		const FVector Place(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]));
		const int32 Count = Promotion->PromoteWitnesses(Place, 5000.f, Args.Num() > 3 ? FCString::Atoi(*Args[3]) : 3).Num();
		UE_LOG(LogDabdabaTraffic, Display, TEXT("%d witnesses, %d promoted NPCs on this server"), Count, Promotion->GetPromotedCount());
	}));
#endif
