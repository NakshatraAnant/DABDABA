// Copyright Dabdaba project. All rights reserved.

// Console commands of the Net and Character systems (docs/manual/WS-D.md lists them). Test builds only.

#include "CoreMinimal.h"

#if DABDABA_WITH_DEBUG_COMMANDS

#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaCharacterMovementComponent.h"
#include "Character/DabdabaInjuryComponent.h"
#include "Character/DabdabaNeedsComponent.h"
#include "Character/DabdabaProgressionComponent.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Net/DabdabaLagTest.h"
#include "Net/DabdabaNetSettings.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/DabdabaRelevancySubsystem.h"

namespace
{
	/** The first player's body: the local one on a client, the first joined one on a server. */
	ADabdabaCharacter* DebugBody(const UWorld* World)
	{
		const ADabdabaPlayerController* Controller = World ? Cast<ADabdabaPlayerController>(World->GetFirstPlayerController()) : nullptr;
		return Controller ? Controller->GetDabdabaCharacter() : nullptr;
	}

	/** State changes only work where the server runs: PIE server world, listen server or the server console. */
	ADabdabaCharacter* DebugAuthorityBody(const UWorld* World)
	{
		ADabdabaCharacter* Body = DebugBody(World);
		if (!Body || !Body->HasAuthority())
		{
			UE_LOG(LogDabdabaNet, Warning, TEXT("This command needs a player and must run on the server."));
			return nullptr;
		}
		return Body;
	}

	float ArgFloat(const TArray<FString>& Args, int32 Index, float Default)
	{
		return Args.IsValidIndex(Index) && Args[Index].IsNumeric() ? FCString::Atof(*Args[Index]) : Default;
	}

	int32 ArgInt(const TArray<FString>& Args, int32 Index, int32 Default)
	{
		return Args.IsValidIndex(Index) && Args[Index].IsNumeric() ? FCString::Atoi(*Args[Index]) : Default;
	}

	FAutoConsoleCommandWithWorldAndArgs NetStatus(TEXT("Dabdaba.Net.Status"), TEXT("Players, ping and connection state."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		const UNetDriver* Driver = World->GetNetDriver();
		UE_LOG(LogDabdabaNet, Display, TEXT("Net mode %d, %d client connections."), static_cast<int32>(World->GetNetMode()), Driver ? Driver->ClientConnections.Num() : 0);
		for (TActorIterator<ADabdabaPlayerState> It(World); It; ++It)
		{
			UE_LOG(LogDabdabaNet, Display, TEXT("  %s '%s' ping %.0f ms%s"), *It->GetCharacterId(), *It->GetPublicName().ToString(), It->GetPingInMilliseconds(), It->IsNewPlayerProtected() ? TEXT(" [new in town]") : TEXT(""));
		}
	}));

	FAutoConsoleCommandWithWorldAndArgs NetLag(TEXT("Dabdaba.Net.Lag"), TEXT("Dabdaba.Net.Lag <one-way ms> [variance ms] [loss %]. 0 0 0 turns it off."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		FDabdabaLagProfile Profile;
		Profile.OneWayLagMs = ArgInt(Args, 0, Profile.OneWayLagMs);
		Profile.VarianceMs = ArgInt(Args, 1, Profile.VarianceMs);
		Profile.LossPercent = ArgInt(Args, 2, Profile.LossPercent);
		const bool bApplied = DabdabaLagTest::ApplyToWorld(World, Profile);
		UE_LOG(LogDabdabaNet, Display, TEXT("Packet simulation %s: %d ms +/- %d ms, %d%% loss."), bApplied ? TEXT("on") : TEXT("not available here"), Profile.OneWayLagMs, Profile.VarianceMs, Profile.LossPercent);
	}));

	FAutoConsoleCommandWithWorldAndArgs NetCorrections(TEXT("Dabdaba.Net.Corrections"), TEXT("Position corrections received (client) and movement violation score (server)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		for (TActorIterator<ADabdabaCharacter> It(World); It; ++It)
		{
			const UDabdabaCharacterMovementComponent* Movement = It->GetDabdabaMovement();
			UE_LOG(LogDabdabaNet, Display, TEXT("  %s: %d corrections, score %.1f, stamina %.0f"), *It->GetName(), Movement->GetCorrectionCount(), Movement->GetMoveValidator().GetScore(), Movement->GetStamina());
		}
	}));

	FAutoConsoleCommandWithWorldAndArgs NetRelevancy(TEXT("Dabdaba.Net.Relevancy"), TEXT("Replicated actors with a Dabdaba relevancy distance."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		TMap<float, int32> Counts;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			const float Distance = UDabdabaRelevancySubsystem::GetRelevancyDistance(*It);
			if (Distance > 0.f)
			{
				++Counts.FindOrAdd(Distance);
			}
		}
		for (const TPair<float, int32>& Count : Counts)
		{
			UE_LOG(LogDabdabaNet, Display, TEXT("  %.0f m: %d actors"), Count.Key / 100.f, Count.Value);
		}
	}));

	FAutoConsoleCommandWithWorldAndArgs NetLagTest(TEXT("Dabdaba.Net.LagTest"), TEXT("Headless movement simulation: [one-way ms] [variance] [loss %] [speed cheat]."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
	{
		FDabdabaLagProfile Profile;
		Profile.OneWayLagMs = ArgInt(Args, 0, Profile.OneWayLagMs);
		Profile.VarianceMs = ArgInt(Args, 1, Profile.VarianceMs);
		Profile.LossPercent = ArgInt(Args, 2, Profile.LossPercent);
		const FDabdabaLagSimulationResult Result = DabdabaLagTest::SimulateMovement(Profile, 60.0, 1, ArgFloat(Args, 3, 1.f));
		UE_LOG(LogDabdabaNet, Display, TEXT("%d/%d moves arrived, %d corrections (largest %.1f cm), %d violations, %s, final error %.2f cm."), Result.MovesDelivered, Result.MovesSent,
			Result.Corrections, Result.LargestCorrectionCm, Result.Violations, Result.bKicked ? TEXT("kicked") : TEXT("not kicked"), Result.FinalErrorCm);
	}));

	FAutoConsoleCommandWithWorldAndArgs NeedsSet(TEXT("Dabdaba.Needs.Set"), TEXT("Dabdaba.Needs.Set <hunger|thirst|energy|hygiene> <0..100>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		static const TArray<FString> Names = {TEXT("hunger"), TEXT("thirst"), TEXT("energy"), TEXT("hygiene")};
		const int32 Need = Args.IsEmpty() ? INDEX_NONE : Names.IndexOfByKey(Args[0].ToLower());
		ADabdabaCharacter* Body = DebugAuthorityBody(World);
		if (Body && Need != INDEX_NONE)
		{
			Body->GetNeeds()->SetNeed(static_cast<EDabdabaNeed>(Need), ArgFloat(Args, 1, 100.f));
		}
	}));

	FAutoConsoleCommandWithWorldAndArgs InjuryHit(TEXT("Dabdaba.Injury.Hit"), TEXT("Dabdaba.Injury.Hit <part 0..5> [damage] [bleed 0..1] [fracture 0..1]. Parts: head torso larm rarm lleg rleg."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ADabdabaCharacter* Body = DebugAuthorityBody(World))
		{
			FDabdabaDamageEvent Event;
			Event.BodyPart = static_cast<EDabdabaBodyPart>(FMath::Clamp(ArgInt(Args, 0, 1), 0, 5));
			Event.Damage = ArgFloat(Args, 1, 20.f);
			Event.BleedChance = ArgFloat(Args, 2, 1.f);
			Event.FractureChance = ArgFloat(Args, 3, 0.f);
			Body->ApplyBodyDamage(Event);
		}
	}));

	FAutoConsoleCommandWithWorldAndArgs InjuryCrash(TEXT("Dabdaba.Injury.Crash"), TEXT("Dabdaba.Injury.Crash <km/h> [1 = enclosed vehicle]"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (ADabdabaCharacter* Body = DebugAuthorityBody(World))
		{
			Body->GetInjuries()->ApplyCrashInjuries(ArgFloat(Args, 0, 50.f), ArgInt(Args, 1, 0) != 0);
		}
	}));

	FAutoConsoleCommandWithWorldAndArgs InjuryHospital(TEXT("Dabdaba.Injury.Hospital"), TEXT("Sends the player to hospital with memory loss."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		if (ADabdabaCharacter* Body = DebugAuthorityBody(World))
		{
			Body->GetInjuries()->SendToHospital(false, true);
		}
	}));

	FAutoConsoleCommandWithWorldAndArgs InjuryStatus(TEXT("Dabdaba.Injury.Status"), TEXT("Health, wounds and timers."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		const ADabdabaCharacter* Body = DebugBody(World);
		if (!Body)
		{
			return;
		}
		const UDabdabaInjuryComponent* Injuries = Body->GetInjuries();
		UE_LOG(LogDabdabaNet, Display, TEXT("Health %.0f/%.0f%s, downed %d s left, ambulance %d s."), Body->GetHealth(), Body->GetMaxHealth(), Injuries->IsDowned() ? TEXT(" DOWN") : TEXT(""), Injuries->GetDownedSecondsLeft(), Injuries->GetAmbulanceSecondsLeft());
		for (const FDabdabaBodyPartState& Part : Injuries->GetBodyParts())
		{
			if (Part.IsHurt())
			{
				UE_LOG(LogDabdabaNet, Display, TEXT("  %s: bleeding %d%s%s"), *UEnum::GetValueAsString(Part.Part), static_cast<int32>(Part.Bleeding), Part.bFractured ? TEXT(" fracture") : TEXT(""), Part.bHeadInjury ? TEXT(" head injury") : TEXT(""));
			}
		}
	}));

	FAutoConsoleCommandWithWorldAndArgs ProgressionXp(TEXT("Dabdaba.Progression.AddXp"), TEXT("Dabdaba.Progression.AddXp <amount>"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const ADabdabaCharacter* Body = DebugAuthorityBody(World);
		if (Body && Body->GetDabdabaPlayerState())
		{
			UDabdabaProgressionComponent* Progression = Body->GetDabdabaPlayerState()->GetProgression();
			Progression->AddXp(ArgInt(Args, 0, 250));
			UE_LOG(LogDabdabaNet, Display, TEXT("Level %d, %lld XP."), Progression->GetLevel(), Progression->GetTotalXp());
		}
	}));
}

#endif // DABDABA_WITH_DEBUG_COMMANDS
