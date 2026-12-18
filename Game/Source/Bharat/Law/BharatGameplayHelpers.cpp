// Copyright [Working title]. All rights reserved.

#include "Law/BharatGameplayHelpers.h"

#include "Backend/BharatServerBackendSubsystem.h"
#include "Character/BharatCharacter.h"
#include "Character/BharatProgressionComponent.h"
#include "Core/BharatContentSubsystem.h"
#include "Core/BharatCollision.h"
#include "Core/BharatSettings.h"
#include "Core/BharatTimeSubsystem.h"
#include "Core/BharatTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Law/BharatLawTypes.h"
#include "Net/BharatPlayerState.h"
#include "Phone/BharatPhoneComponent.h"
#include "Phone/BharatPhoneTypes.h"
#include "Platform/BharatRemoteConfigSubsystem.h"
#include "Vehicles/BharatVehiclePawn.h"

const TMap<FName, float>& FBharatTuning::Defaults()
{
	// One line per tunable: key, default, and why it has that value (docs/manual/WS-F.md lists them for live ops).
	static const TMap<FName, float> Values = {
		// Law
		{TEXT("law.police_sight_m"), 60.f},             // how far an officer notices a wanted player in the open
		{TEXT("law.player_police_per_npc_unit"), 2.f},  // two on-duty players replace one NPC unit
		{TEXT("law.npc_police_max"), 16.f},             // NPC police on one server at once (mobile CPU budget)
		{TEXT("law.npc_arrest_yield_m"), 40.f},         // an NPC hands an arrest to a player officer this close
		{TEXT("law.rp_context_window_s"), 120.f},       // how long an attack, aim or talk counts as roleplay context
		{TEXT("law.cuff_seconds"), 2.5f},               // cuffing channel
		{TEXT("law.cuff_range_cm"), 200.f},
		{TEXT("law.frisk_range_cm"), 200.f},
		{TEXT("law.escort_offset_cm"), 90.f},
		{TEXT("law.lockup_radius_m"), 8.f},             // booking needs the suspect at the lock-up
		{TEXT("law.roadblock_lead_s"), 8.f},
		{TEXT("law.roadblock_min_ahead_m"), 120.f},
		{TEXT("law.roadblock_lifetime_s"), 180.f},
		{TEXT("law.warrant_valid_game_days"), 1.f},
		{TEXT("law.dispatch_interval_s"), 2.f},
		{TEXT("law.special_unit_officers"), 2.f},       // NPC officers a rank 6+ player brings with one call
		{TEXT("law.special_unit_cooldown_s"), 120.f},
		{TEXT("law.npc_spawn_distance_m"), 90.f},       // far enough to arrive instead of popping into view
		{TEXT("law.npc_despawn_s"), 45.f},              // idle response units leave after this
		{TEXT("law.npc_transport_s"), 8.f},             // a cuffed suspect waits this long for the NPC police van
		{TEXT("law.npc_reuse_m"), 150.f},               // an idle unit this close answers before a new one is sent
		{TEXT("law.patrol_active_m"), 200.f},           // patrol officers exist while a player is this close
		{TEXT("law.npc_inaccuracy_deg"), 3.5f},
		{TEXT("law.npc_engage_range_m"), 30.f},
		{TEXT("law.vehicle_dismount_m"), 15.f},
		{TEXT("law.ad_reward_poll_s"), 15.f},           // how often a jail sentence checks for an earned ad minute
		// Robbery and heist
		{TEXT("robbery.till_seconds"), 20.f},           // holding a shop at gunpoint until the till is emptied
		{TEXT("robbery.max_distance_cm"), 600.f},       // robber must stay in the shop
		{TEXT("robbery.shop_cooldown_s"), 14400.f},     // one game day, the same as Nakama's own per-shop cooldown
		{TEXT("heist.scout_seconds"), 60.f},
		{TEXT("heist.entry_seconds"), 45.f},
		{TEXT("heist.vault_seconds"), 90.f},
		{TEXT("heist.getaway_timeout_s"), 900.f},
		// Combat
		{TEXT("combat.aim_tolerance_deg"), 3.f},        // latency slack on top of spread and recoil
		{TEXT("combat.muzzle_tolerance_cm"), 150.f},    // client muzzle may be this far from the server's view
		{TEXT("combat.limb_fracture_damage_ref"), 50.f},
		{TEXT("combat.melee_tolerance_cm"), 40.f},
		{TEXT("combat.fire_burst_capacity"), 2.f},
		{TEXT("combat.projectile_step_s"), 0.0333f},    // one server tick per ballistic segment
		{TEXT("combat.suspicious_shots_flag"), 20.f},   // rejected shots per session before a moderation flag
		{TEXT("combat.max_exit_search_cm"), 120.f},     // thickest obstacle we look through for an exit point
		{TEXT("combat.aim_assist_cone_deg"), 8.f},
		{TEXT("combat.aim_assist_max_m"), 60.f},
		{TEXT("combat.aim_assist_pull_deg_s"), 30.f},
		{TEXT("combat.cover_snap_cm"), 150.f},
		{TEXT("combat.holster_seconds"), 0.4f},
		// Jobs
		{TEXT("jobs.crash_speed_drop_kmh"), 15.f},      // sudden loss of speed in one sample counts as a crash
		{TEXT("jobs.sample_interval_s"), 0.5f},
		{TEXT("jobs.pickup_min_m"), 250.f},             // nearest and farthest trips the dispatcher offers
		{TEXT("jobs.pickup_max_m"), 2500.f},
		{TEXT("jobs.stopped_speed_kmh"), 5.f},
		{TEXT("jobs.fast_trip_kmh"), 25.f},             // straight-line average that earns the "fast" tip
		{TEXT("jobs.salary_reminder_s"), 900.f},
		{TEXT("jobs.arrive_radius_m"), 20.f},
		{TEXT("jobs.vendor_npc_customers_per_minute"), 4.f},
		{TEXT("jobs.vendor_cart_spacing_m"), 15.f},
		{TEXT("jobs.vendor_queue_max"), 5.f},
		{TEXT("jobs.vendor_customer_range_cm"), 400.f},
		{TEXT("jobs.mechanic_steps"), 5.f},
		{TEXT("jobs.mechanic_step_interval_s"), 1.2f},
		{TEXT("jobs.mechanic_window_s"), 0.35f},
		{TEXT("jobs.mechanic_range_cm"), 400.f},
		{TEXT("jobs.courier_search_range_cm"), 250.f},
		{TEXT("jobs.fare_offer_timeout_s"), 30.f},
	};
	return Values;
}

float FBharatTuning::Get(const UObject* WorldContext, FName Key)
{
	const float* Default = Defaults().Find(Key);
	if (!Default)
	{
		UE_LOG(LogBharatLaw, Error, TEXT("Unknown tunable %s"), *Key.ToString());
		return 0.f;
	}
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	if (const UBharatRemoteConfigSubsystem* RemoteConfig = GameInstance ? GameInstance->GetSubsystem<UBharatRemoteConfigSubsystem>() : nullptr)
	{
		return RemoteConfig->GetFloat(Key, *Default);
	}
	return *Default;
}

int32 FBharatTuning::GetInt(const UObject* WorldContext, FName Key)
{
	return FMath::RoundToInt(Get(WorldContext, Key));
}

int32 FBharatTuning::MaxFirLevel(const UObject* WorldContext)
{
	const int32 Fallback = UBharatSettings::Get()->MaxFirLevel;
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	int32 Level = Fallback;
	if (const UBharatRemoteConfigSubsystem* RemoteConfig = GameInstance ? GameInstance->GetSubsystem<UBharatRemoteConfigSubsystem>() : nullptr)
	{
		Level = RemoteConfig->GetInt(TEXT("law.max_fir_level"), Fallback);
	}
	return FMath::Clamp(Level, 1, 5);
}

namespace BharatGameplay
{
	UBharatContentSubsystem* GetContent(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	}

	void CallServerRpc(const UObject* WorldContext, const FString& RpcId, const TSharedRef<FJsonObject>& Payload, FBharatRpcComplete OnComplete)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		UBharatServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;
		if (!Backend)
		{
			UE_LOG(LogBharatLaw, Warning, TEXT("%s not sent: no server backend in this world"), *RpcId);
			FBharatRpcResult Result;
			Result.bOk = false;
			Result.HttpStatus = 0;
			Result.Reason = TEXT("no_backend");
			OnComplete.ExecuteIfBound(Result);
			return;
		}
		Backend->CallServerRpc(RpcId, Payload, OnComplete);
	}

	ABharatCharacter* AsBharatCharacter(AActor* Actor)
	{
		return Cast<ABharatCharacter>(Actor);
	}

	ABharatPlayerState* GetBharatPlayerState(const AActor* PawnOrCharacter)
	{
		// A driving player's controller possesses the vehicle, so the body remembers its own player state.
		if (const ABharatCharacter* Character = Cast<ABharatCharacter>(PawnOrCharacter))
		{
			return Character->GetBharatPlayerState();
		}
		const APawn* Pawn = Cast<APawn>(PawnOrCharacter);
		return Pawn ? Pawn->GetPlayerState<ABharatPlayerState>() : nullptr;
	}

	FString GetCharacterId(const AActor* PawnOrCharacter)
	{
		const ABharatPlayerState* PlayerState = GetBharatPlayerState(PawnOrCharacter);
		return PlayerState ? PlayerState->GetCharacterId() : FString();
	}

	const FBharatPlayerProfile* GetProfile(const AActor* PawnOrCharacter)
	{
		const ABharatPlayerState* PlayerState = GetBharatPlayerState(PawnOrCharacter);
		return PlayerState ? &PlayerState->GetProfile() : nullptr;
	}

	bool IsPlayerPawn(const AActor* Pawn)
	{
		const ABharatPlayerState* PlayerState = GetBharatPlayerState(Pawn);
		return PlayerState && !PlayerState->IsABot();
	}

	bool IsNewPlayerProtected(const AActor* Pawn)
	{
		const ABharatPlayerState* PlayerState = GetBharatPlayerState(Pawn);
		return PlayerState && PlayerState->IsNewPlayerProtected();
	}

	int64 NowUnix(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		if (const UBharatTimeSubsystem* Time = World ? World->GetSubsystem<UBharatTimeSubsystem>() : nullptr)
		{
			return Time->GetServerUnixSeconds();
		}
		return FDateTime::UtcNow().ToUnixTimestamp();
	}

	void Notify(const AActor* Pawn, FName App, const FText& Title, const FText& Body)
	{
		const ABharatPlayerState* PlayerState = GetBharatPlayerState(Pawn);
		APlayerController* Controller = PlayerState ? PlayerState->GetPlayerController() : nullptr;
		if (!Controller)
		{
			return;
		}
		FBharatPhoneNotification Notification;
		Notification.App = App;
		Notification.Title = Title;
		Notification.Body = Body;
		UBharatPhoneComponent::PushNotification(Controller, Notification);
	}

	FVector EyeLocation(const AActor* Actor)
	{
		if (const APawn* Pawn = Cast<APawn>(Actor))
		{
			return Pawn->GetPawnViewLocation();
		}
		return Actor ? Actor->GetActorLocation() : FVector::ZeroVector;
	}

	bool HasLineOfSight(const UWorld* World, const FVector& From, const FVector& To, const AActor* IgnoreA, const AActor* IgnoreB)
	{
		if (!World)
		{
			return false;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BharatLineOfSight), /*bTraceComplex*/ false);
		if (IgnoreA)
		{
			Params.AddIgnoredActor(IgnoreA);
		}
		if (IgnoreB)
		{
			Params.AddIgnoredActor(IgnoreB);
		}
		return !World->LineTraceTestByChannel(From, To, BharatCollision::LineOfSight, Params);
	}

	TSharedRef<FJsonObject> CharacterPayload(const FString& CharacterId)
	{
		TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
		Payload->SetStringField(TEXT("character_id"), CharacterId);
		return Payload;
	}

	TSharedRef<FJsonObject> KeyedPayload(const FString& CharacterId)
	{
		TSharedRef<FJsonObject> Payload = CharacterPayload(CharacterId);
		Payload->SetStringField(TEXT("idempotency_key"), BharatNewIdempotencyKey());
		return Payload;
	}

	UBharatProgressionComponent* GetProgression(const AActor* Pawn)
	{
		const ABharatCharacter* Character = Cast<ABharatCharacter>(Pawn);
		if (UBharatProgressionComponent* OnBody = Character ? Character->FindComponentByClass<UBharatProgressionComponent>() : nullptr)
		{
			return OnBody;
		}
		const ABharatPlayerState* PlayerState = GetBharatPlayerState(Pawn);
		return PlayerState ? PlayerState->FindComponentByClass<UBharatProgressionComponent>() : nullptr;
	}

	ABharatCharacter* GetCharacterFrom(AActor* PawnOrVehicle)
	{
		if (ABharatCharacter* Character = Cast<ABharatCharacter>(PawnOrVehicle))
		{
			return Character;
		}
		const ABharatVehiclePawn* Vehicle = Cast<ABharatVehiclePawn>(PawnOrVehicle);
		return Vehicle ? Vehicle->GetDriver() : nullptr;
	}

	ABharatVehiclePawn* GetDrivenVehicle(const AActor* CharacterActor)
	{
		const ABharatCharacter* Character = Cast<ABharatCharacter>(CharacterActor);
		ABharatVehiclePawn* Vehicle = Character ? Cast<ABharatVehiclePawn>(Character->GetCurrentVehicle()) : nullptr;
		return Vehicle && Vehicle->GetDriver() == Character ? Vehicle : nullptr;
	}
}
