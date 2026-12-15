// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatComponentInjection.generated.h"

struct FComponentRequestHandle;

/** Where an injected component is created. Replicated components are created on the server and replicate to clients. */
enum class EBharatInjectWhere : uint8
{
	/** Server (dedicated or listen) only. Use for replicated components and server-only logic. */
	Server,
	/** Clients only (including the listen-server host's own view). Use for cosmetic or input-only components. */
	Client,
	/** Everywhere. Use for non-replicated components that both sides need. */
	Everywhere
};

struct BHARAT_API FBharatComponentInjection
{
	UClass* (*GetActorClass)() = nullptr;
	UClass* (*GetComponentClass)() = nullptr;
	EBharatInjectWhere Where = EBharatInjectWhere::Server;
};

BHARAT_API TArray<FBharatComponentInjection>& GetBharatComponentInjections();

#define BHARAT_INJECT_CONCAT_INNER(A, B) A##B
#define BHARAT_INJECT_CONCAT(A, B) BHARAT_INJECT_CONCAT_INNER(A, B)

/**
 * Adds ComponentClass to every ActorClass actor through the Modular Gameplay framework, so systems attach to the
 * character, player state, controller or vehicle without editing those classes (docs/dev/CONTRACTS.md, section 6).
 * Example: BHARAT_INJECT_COMPONENT(ABharatCharacter, UBharatWantedComponent, EBharatInjectWhere::Server);
 */
#define BHARAT_INJECT_COMPONENT(ActorClass, ComponentClass, WhereValue) \
	static const bool BHARAT_INJECT_CONCAT(GBharatInjected_, __LINE__) = []() \
	{ \
		GetBharatComponentInjections().Add({&ActorClass::StaticClass, &ComponentClass::StaticClass, WhereValue}); \
		return true; \
	}()

/** Applies every registered injection to the world when play begins. Actors must call AddGameFrameworkComponentReceiver. */
UCLASS()
class BHARAT_API UBharatComponentInjectionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Decides whether a registration applies in a world with this net mode. Public for tests. */
	static bool AppliesToNetMode(EBharatInjectWhere Where, ENetMode NetMode);

private:
	TArray<TSharedPtr<FComponentRequestHandle>> RequestHandles;
};
