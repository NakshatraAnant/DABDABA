// Copyright [Working title]. All rights reserved.

#include "Core/BharatComponentInjection.h"

#include "Components/GameFrameworkComponentManager.h"
#include "Core/BharatLog.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

TArray<FBharatComponentInjection>& GetBharatComponentInjections()
{
	static TArray<FBharatComponentInjection> Injections;
	return Injections;
}

bool UBharatComponentInjectionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

bool UBharatComponentInjectionSubsystem::AppliesToNetMode(EBharatInjectWhere Where, ENetMode NetMode)
{
	const bool bHasServer = NetMode != NM_Client;
	const bool bHasClient = NetMode != NM_DedicatedServer;
	switch (Where)
	{
	case EBharatInjectWhere::Server:
		return bHasServer;
	case EBharatInjectWhere::Client:
		return bHasClient;
	case EBharatInjectWhere::Everywhere:
	default:
		return true;
	}
}

void UBharatComponentInjectionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	UGameInstance* GameInstance = InWorld.GetGameInstance();
	UGameFrameworkComponentManager* Manager = GameInstance ? GameInstance->GetSubsystem<UGameFrameworkComponentManager>() : nullptr;
	if (!Manager)
	{
		UE_LOG(LogBharatCore, Error, TEXT("ModularGameplay is not enabled; no components injected"));
		return;
	}

	const ENetMode NetMode = InWorld.GetNetMode();
	for (const FBharatComponentInjection& Injection : GetBharatComponentInjections())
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
	UE_LOG(LogBharatCore, Log, TEXT("Injected %d component requests (net mode %d)"), RequestHandles.Num(), static_cast<int32>(NetMode));
}

void UBharatComponentInjectionSubsystem::Deinitialize()
{
	// Releasing the handles removes the requests and the components they added.
	RequestHandles.Reset();
	Super::Deinitialize();
}
