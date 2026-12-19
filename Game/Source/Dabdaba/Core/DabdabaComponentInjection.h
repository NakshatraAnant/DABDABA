// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaComponentInjection.generated.h"

struct FComponentRequestHandle;

/** Where an injected component is created. Replicated components are created on the server and replicate to clients. */
enum class EDabdabaInjectWhere : uint8
{
	/** Server (dedicated or listen) only. Use for replicated components and server-only logic. */
	Server,
	/** Clients only (including the listen-server host's own view). Use for cosmetic or input-only components. */
	Client,
	/** Everywhere. Use for non-replicated components that both sides need. */
	Everywhere
};

struct DABDABA_API FDabdabaComponentInjection
{
	UClass* (*GetActorClass)() = nullptr;
	UClass* (*GetComponentClass)() = nullptr;
	EDabdabaInjectWhere Where = EDabdabaInjectWhere::Server;
};

DABDABA_API TArray<FDabdabaComponentInjection>& GetDabdabaComponentInjections();

#define DABDABA_INJECT_CONCAT_INNER(A, B) A##B
#define DABDABA_INJECT_CONCAT(A, B) DABDABA_INJECT_CONCAT_INNER(A, B)

/**
 * Adds ComponentClass to every ActorClass actor through the Modular Gameplay framework, so systems attach to the
 * character, player state, controller or vehicle without editing those classes (docs/dev/CONTRACTS.md, section 6).
 * Example: DABDABA_INJECT_COMPONENT(ADabdabaCharacter, UDabdabaWantedComponent, EDabdabaInjectWhere::Server);
 */
#define DABDABA_INJECT_COMPONENT(ActorClass, ComponentClass, WhereValue) \
	static const bool DABDABA_INJECT_CONCAT(GDabdabaInjected_, __LINE__) = []() \
	{ \
		GetDabdabaComponentInjections().Add({&ActorClass::StaticClass, &ComponentClass::StaticClass, WhereValue}); \
		return true; \
	}()

/** Applies every registered injection to the world when play begins. Actors must call AddGameFrameworkComponentReceiver. */
UCLASS()
class DABDABA_API UDabdabaComponentInjectionSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Decides whether a registration applies in a world with this net mode. Public for tests. */
	static bool AppliesToNetMode(EDabdabaInjectWhere Where, ENetMode NetMode);

private:
	TArray<TSharedPtr<FComponentRequestHandle>> RequestHandles;
};
