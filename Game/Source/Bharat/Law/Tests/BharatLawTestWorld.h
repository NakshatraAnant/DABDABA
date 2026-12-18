// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Character/BharatCharacter.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"

namespace BharatLawTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter;

	/** A small authoritative world without game instance, backend or content tables: documented defaults apply. */
	class FTestWorld
	{
	public:
		FTestWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BharatLawTest"));
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->SetBegunPlay(true);
		}

		~FTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		ABharatCharacter* SpawnCharacter(const FVector& Location)
		{
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ABharatCharacter* Character = World->SpawnActor<ABharatCharacter>(Location, FRotator::ZeroRotator, Parameters);
			Character->GetCharacterMovement()->GravityScale = 0.f; // there is no floor to stand on
			return Character;
		}

		/** The injected component, or one added by hand: injection needs a game instance, which this world has not. */
		template <typename TComponent>
		static TComponent* Give(AActor* Actor)
		{
			TComponent* Component = Actor->FindComponentByClass<TComponent>();
			if (!Component)
			{
				Component = NewObject<TComponent>(Actor);
				Actor->AddInstanceComponent(Component);
				Component->RegisterComponent();
			}
			return Component;
		}

		void Tick(float Seconds)
		{
			constexpr float Frame = 0.1f;
			for (float Time = 0.f; Time < Seconds; Time += Frame)
			{
				World->Tick(LEVELTICK_All, Frame);
				++GFrameCounter; // the timer manager runs once per engine frame number
			}
		}

		UWorld* World = nullptr;
	};
}

#endif
