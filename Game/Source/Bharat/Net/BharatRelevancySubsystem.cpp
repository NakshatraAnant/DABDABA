// Copyright Bharat project. All rights reserved.

#include "Net/BharatRelevancySubsystem.h"

#include "Character/BharatCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Net/BharatNetSettings.h"
#include "WheeledVehiclePawn.h"

DEFINE_LOG_CATEGORY(LogBharatNet);

bool UBharatRelevancySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UBharatRelevancySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Before construction finishes: the distance must be set when Iris first sees the actor.
	PreSpawnHandle = GetWorld()->AddOnActorPreSpawnInitialization(FOnActorSpawned::FDelegate::CreateStatic(&UBharatRelevancySubsystem::ApplyRelevancy));
}

void UBharatRelevancySubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client)
	{
		for (TActorIterator<AActor> It(&InWorld); It; ++It)
		{
			ApplyRelevancy(*It);
		}
	}
}

void UBharatRelevancySubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorPreSpawnInitialization(PreSpawnHandle);
	}
	Super::Deinitialize();
}

float UBharatRelevancySubsystem::GetRelevancyDistance(const AActor* Actor)
{
	if (!Actor || !Actor->GetIsReplicated() || Actor->bAlwaysRelevant || Actor->bOnlyRelevantToOwner)
	{
		return 0.f;
	}
	const UBharatNetSettings* Settings = GetDefault<UBharatNetSettings>();
	if (Actor->ActorHasTag(Settings->SmallObjectTag))
	{
		return Settings->SmallObjectDistance;
	}
	return Actor->IsA<ABharatCharacter>() || Actor->IsA<AWheeledVehiclePawn>() ? Settings->PlayerAndVehicleDistance : 0.f;
}

void UBharatRelevancySubsystem::ApplyRelevancy(AActor* Actor)
{
	const float Distance = GetRelevancyDistance(Actor);
	if (Distance > 0.f)
	{
		Actor->SetNetCullDistanceSquared(FMath::Square(Distance));
	}
}
