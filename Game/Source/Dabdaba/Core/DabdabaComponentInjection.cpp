// Copyright DABDABA. All rights reserved.

#include "Core/DabdabaComponentInjection.h"

#include "Components/GameFrameworkComponentManager.h"
#include "Core/DabdabaLog.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

TArray<FDabdabaComponentInjection>& GetDabdabaComponentInjections()
{
	static TArray<FDabdabaComponentInjection> Injections;
	return Injections;
}

bool UDabdabaComponentInjectionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

bool UDabdabaComponentInjectionSubsystem::AppliesToNetMode(EDabdabaInjectWhere Where, ENetMode NetMode)
{
	const bool bHasServer = NetMode != NM_Client;
	const bool bHasClient = NetMode != NM_DedicatedServer;
	switch (Where)
	{
	case EDabdabaInjectWhere::Server:
		return bHasServer;
	case EDabdabaInjectWhere::Client:
		return bHasClient;
	case EDabdabaInjectWhere::Everywhere:
	default:
		return true;
	}
}

void UDabdabaComponentInjectionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	UGameInstance* GameInstance = InWorld.GetGameInstance();
	UGameFrameworkComponentManager* Manager = GameInstance ? GameInstance->GetSubsystem<UGameFrameworkComponentManager>() : nullptr;
	if (!Manager)
	{
		UE_LOG(LogDabdabaCore, Error, TEXT("ModularGameplay is not enabled; no components injected"));
		return;
	}

	const ENetMode NetMode = InWorld.GetNetMode();
	for (const FDabdabaComponentInjection& Injection : GetDabdabaComponentInjections())
	{
		if (!AppliesToNetMode(Injection.Where, NetMode))
		{
			continue;
		}
		UClass* ActorClass = Injection.GetActorClass();
		UClass* ComponentClass = Injection.GetComponentClass();
		if (ActorClass && ComponentClass)
		{
			RequestHandles.Add(Manager->AddComponentRequest(TSoftClassPtr<AActor>(ActorClass), ComponentClass));
		}
	}
	UE_LOG(LogDabdabaCore, Log, TEXT("Injected %d component requests (net mode %d)"), RequestHandles.Num(), static_cast<int32>(NetMode));
}

void UDabdabaComponentInjectionSubsystem::Deinitialize()
{
	// Releasing the handles removes the requests and the components they added.
	RequestHandles.Reset();
	Super::Deinitialize();
}
