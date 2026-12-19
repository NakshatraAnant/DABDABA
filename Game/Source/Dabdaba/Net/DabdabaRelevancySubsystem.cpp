// Copyright Dabdaba project. All rights reserved.

#include "Net/DabdabaRelevancySubsystem.h"

#include "Character/DabdabaCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "Net/DabdabaNetSettings.h"
#include "WheeledVehiclePawn.h"

DEFINE_LOG_CATEGORY(LogDabdabaNet);

bool UDabdabaRelevancySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && Super::ShouldCreateSubsystem(Outer);
}

void UDabdabaRelevancySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Before construction finishes: the distance must be set when Iris first sees the actor.
	PreSpawnHandle = GetWorld()->AddOnActorPreSpawnInitialization(FOnActorSpawned::FDelegate::CreateStatic(&UDabdabaRelevancySubsystem::ApplyRelevancy));
}

void UDabdabaRelevancySubsystem::OnWorldBeginPlay(UWorld& InWorld)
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

void UDabdabaRelevancySubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorPreSpawnInitialization(PreSpawnHandle);
	}
	Super::Deinitialize();
}

float UDabdabaRelevancySubsystem::GetRelevancyDistance(const AActor* Actor)
{
	if (!Actor || !Actor->GetIsReplicated() || Actor->bAlwaysRelevant || Actor->bOnlyRelevantToOwner)
	{
		return 0.f;
	}
	const UDabdabaNetSettings* Settings = GetDefault<UDabdabaNetSettings>();
	if (Actor->ActorHasTag(Settings->SmallObjectTag))
	{
		return Settings->SmallObjectDistance;
	}
	return Actor->IsA<ADabdabaCharacter>() || Actor->IsA<AWheeledVehiclePawn>() ? Settings->PlayerAndVehicleDistance : 0.f;
}

void UDabdabaRelevancySubsystem::ApplyRelevancy(AActor* Actor)
{
	const float Distance = GetRelevancyDistance(Actor);
	if (Distance > 0.f)
	{
		Actor->SetNetCullDistanceSquared(FMath::Square(Distance));
	}
}
