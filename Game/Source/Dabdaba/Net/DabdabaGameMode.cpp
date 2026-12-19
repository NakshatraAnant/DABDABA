// Copyright Dabdaba project. All rights reserved.

#include "Net/DabdabaGameMode.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaServerBackendSubsystem.h"
#include "Character/DabdabaAppearance.h"
#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaCharacterData.h"
#include "Character/DabdabaCharacterMovementComponent.h"
#include "Character/DabdabaInjuryComponent.h"
#include "Character/DabdabaNeedsComponent.h"
#include "Character/DabdabaProgressionComponent.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/DabdabaGameState.h"
#include "Net/DabdabaNetSettings.h"
#include "Net/DabdabaPlayerController.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaFactionComponent.h"
#include "Net/DabdabaPlayerState.h"
#include "Social/DabdabaVoiceStateComponent.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "DabdabaGameMode"

namespace
{
	/** How long an accepted player may take from validation to joining (slow phones load the map in between). */
	constexpr double AcceptedJoinLifetime = 180.0;

	/** A moderator's kick or mute takes effect within this time. */
	constexpr float ModerationPollSeconds = 10.f;

	UDabdabaServerBackendSubsystem* GetServerBackend(const UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;
	}

	int64 ServerNow(const UWorld* World)
	{
		const UDabdabaTimeSubsystem* Time = World ? World->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr;
		return Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
	}

	bool IsUsablePosition(const FTransform& Transform)
	{
		const FVector Location = Transform.GetLocation();
		return !Transform.ContainsNaN() && !Location.IsNearlyZero(1.0) && Location.GetAbsMax() < 1.0e8;
	}
}

ADabdabaGameMode::ADabdabaGameMode()
{
	DefaultPawnClass = ADabdabaCharacter::StaticClass();
	PlayerControllerClass = ADabdabaPlayerController::StaticClass();
	PlayerStateClass = ADabdabaPlayerState::StaticClass();
	GameStateClass = ADabdabaGameState::StaticClass();
	bUseSeamlessTravel = false;
}

void ADabdabaGameMode::BeginPlay()
{
	Super::BeginPlay();
	const UDabdabaNetSettings* Settings = GetDefault<UDabdabaNetSettings>();
	GetWorldTimerManager().SetTimer(SaveTimer, this, &ADabdabaGameMode::SaveAll, Settings->SaveIntervalSeconds, true);
	GetWorldTimerManager().SetTimer(HeartbeatTimer, this, &ADabdabaGameMode::SendHeartbeats, Settings->HeartbeatIntervalSeconds, true);
	GetWorldTimerManager().SetTimer(ModerationTimer, this, &ADabdabaGameMode::PollModeration, ModerationPollSeconds, true);
}

void ADabdabaGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Server shutdown (update, restart): the backend subsystem outlives the world and sends these before exit.
	SaveAll();
	GetWorldTimerManager().ClearAllTimersForObject(this);
	Super::EndPlay(EndPlayReason);
}

// --- Joining ---

FString ADabdabaGameMode::JoinKey(const FString& Options)
{
	return UGameplayStatics::ParseOption(Options, TEXT("char")) + TEXT(":") + UGameplayStatics::ParseOption(Options, TEXT("nk"));
}

bool ADabdabaGameMode::AllowsUnvalidatedJoin() const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	// Only on a developer's machine: play-in-editor without a local Nakama, or an explicit switch for the lag test.
	const UDabdabaServerBackendSubsystem* Backend = GetServerBackend(GetWorld());
	return (!Backend || !Backend->IsConfigured()) && (GIsEditor || FParse::Param(FCommandLine::Get(), TEXT("DabdabaAllowGuests")));
#endif
}

void ADabdabaGameMode::PreLoginAsync(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, const FOnPreLoginCompleteDelegate& OnComplete)
{
	// The engine's own checks (server full, login errors) and the pre-login event come first.
	FString Error;
	PreLogin(Options, Address, UniqueId, Error);
	if (!Error.IsEmpty() || AllowsUnvalidatedJoin())
	{
		OnComplete.ExecuteIfBound(Error);
		return;
	}

	UDabdabaServerBackendSubsystem* Backend = GetServerBackend(GetWorld());
	const FString Token = UGameplayStatics::ParseOption(Options, TEXT("nk"));
	const FString CharacterId = UGameplayStatics::ParseOption(Options, TEXT("char"));
	if (!Backend || !Backend->IsConfigured())
	{
		UE_LOG(LogDabdabaNet, Error, TEXT("Join refused: DABDABA_NAKAMA_HTTP_KEY is not set on this server."));
		OnComplete.ExecuteIfBound(DescribeRefusal(TEXT("unavailable")).ToString());
		return;
	}
	if (Token.IsEmpty() || CharacterId.IsEmpty())
	{
		OnComplete.ExecuteIfBound(DescribeRefusal(TEXT("invalid_token")).ToString());
		return;
	}

	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("token"), Token);
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	Payload->SetStringField(TEXT("server_id"), Backend->GetServerId());

	// The engine waits without a limit, so the answer is given exactly once: by Nakama or by this timeout.
	const FString Key = JoinKey(Options);
	const TSharedRef<bool> bAnswered = MakeShared<bool>(false);
	TWeakObjectPtr<ADabdabaGameMode> WeakThis(this);
	FTimerHandle TimeoutHandle;
	GetWorldTimerManager().SetTimer(TimeoutHandle, FTimerDelegate::CreateLambda([OnComplete, bAnswered]()
	{
		if (!*bAnswered)
		{
			*bAnswered = true;
			OnComplete.ExecuteIfBound(DescribeRefusal(TEXT("unavailable")).ToString());
		}
	}), GetDefault<UDabdabaNetSettings>()->LoginTimeoutSeconds, false);

	Backend->CallServerRpc(TEXT("srv_session_validate"), Payload, FDabdabaRpcComplete::CreateLambda(
		[WeakThis, Key, bAnswered, TimeoutHandle, OnComplete](const FDabdabaRpcResult& Result)
	{
		ADabdabaGameMode* Self = WeakThis.Get();
		if (!Self || *bAnswered)
		{
			return;
		}
		*bAnswered = true;
		FTimerHandle Handle = TimeoutHandle;
		Self->GetWorldTimerManager().ClearTimer(Handle);

		FPendingJoin Join;
		FString Reason = Result.Reason;
		bool bAccepted = Result.bOk && Result.Payload.IsValid();
		if (bAccepted)
		{
			Join.Validation = DabdabaBackendJson::ParseSessionValidation(*Result.Payload);
			bAccepted = Join.Validation.bValid;
			Reason = Join.Validation.Reason;
		}
		Join.Payload = Result.Payload;
		Self->FinishValidation(Key, bAccepted ? FString() : DescribeRefusal(Reason).ToString(), MoveTemp(Join), OnComplete);
	}));
}

void ADabdabaGameMode::FinishValidation(const FString& Key, const FString& Error, FPendingJoin&& Join, const FOnPreLoginCompleteDelegate& OnComplete)
{
	const double Now = FPlatformTime::Seconds();
	for (auto It = Accepted.CreateIterator(); It; ++It)
	{
		if (It.Value().ExpiresAt < Now)
		{
			It.RemoveCurrent();
		}
	}
	if (Error.IsEmpty())
	{
		Join.ExpiresAt = Now + AcceptedJoinLifetime;
		Accepted.Add(Key, MoveTemp(Join));
	}
	else
	{
		UE_LOG(LogDabdabaNet, Log, TEXT("Join refused: %s"), *Error);
	}
	OnComplete.ExecuteIfBound(Error);
}

FText ADabdabaGameMode::DescribeRefusal(const FString& Reason)
{
	if (Reason == TEXT("banned"))
	{
		return LOCTEXT("Banned", "This account is banned. You can appeal from the help page.");
	}
	if (Reason == TEXT("below_minimum_age"))
	{
		return LOCTEXT("TooYoung", "DABDABA is only for players aged 18 and over.");
	}
	if (Reason == TEXT("playtime_limit_reached"))
	{
		return LOCTEXT("Playtime", "You have reached your play time for today. See you tomorrow!");
	}
	if (Reason == TEXT("character_not_found") || Reason == TEXT("character_missing"))
	{
		return LOCTEXT("Character", "This character does not live in this city.");
	}
	if (Reason == TEXT("profile_missing") || Reason.StartsWith(TEXT("invalid_")))
	{
		return LOCTEXT("SignIn", "Your sign-in has expired. Sign in again.");
	}
	return LOCTEXT("Unavailable", "The city is not answering right now. Try again in a minute.");
}

FString ADabdabaGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString EngineError = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	ADabdabaPlayerState* PlayerState = NewPlayerController ? NewPlayerController->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	if (!EngineError.IsEmpty() || !PlayerState)
	{
		return EngineError.IsEmpty() ? FString(TEXT("No player state.")) : EngineError;
	}

	FPendingJoin Join;
	if (!Accepted.RemoveAndCopyValue(JoinKey(Options), Join))
	{
		// A local world (main menu, creator, editor preview) has no remote players to check.
		const bool bLocalWorld = GetNetMode() == NM_Standalone;
		if (!bLocalWorld && !AllowsUnvalidatedJoin())
		{
			return DescribeRefusal(TEXT("invalid_token")).ToString();
		}
		Join.Validation.bValid = true;
		Join.Validation.bFirstJoin = true;
		Join.Validation.Profile.UserId = FString::Printf(TEXT("local-%d"), PlayerState->GetPlayerId());
		Join.Validation.Profile.CharacterId = FString::Printf(TEXT("local-%d"), PlayerState->GetPlayerId());
		Join.Validation.Profile.CharacterName = FString::Printf(TEXT("Guest %d"), PlayerState->GetPlayerId());
	}

	FDabdabaPlayerProfile& Profile = Join.Validation.Profile;
	if (Join.Validation.bNewPlayer)
	{
		const int64 Minutes = DabdabaCharacterData::GetEconomy(DabdabaCharacterData::GetContent(this)).NewPlayerProtectionPlaytimeMinutes;
		Profile.NewPlayerUntilUnix = ServerNow(GetWorld()) + Minutes * 60;
	}
	TakeOverFromOldConnection(Join, NewPlayerController);
	PlayerState->SetProfile(Profile);
	PlayerState->SetWardrobe(Join.Validation.Wardrobe);
	if (UGameplayStatics::HasOption(Options, TEXT("returning")))
	{
		ReturningPlayers.Add(NewPlayerController);
	}
	Joining.Add(NewPlayerController, MoveTemp(Join));
	return FString();
}

void ADabdabaGameMode::TakeOverFromOldConnection(FPendingJoin& Join, const APlayerController* NewPlayer)
{
	if (Join.Validation.Profile.CharacterId.IsEmpty())
	{
		return;
	}
	// A phone that changed networks reconnects before the old connection times out. The body in the world is newer than
	// the saved state, so the new connection continues from it.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ADabdabaPlayerController* Other = Cast<ADabdabaPlayerController>(It->Get());
		const ADabdabaPlayerState* OtherState = Other && Other != NewPlayer ? Other->GetPlayerState<ADabdabaPlayerState>() : nullptr;
		if (!OtherState || OtherState->GetCharacterId() != Join.Validation.Profile.CharacterId)
		{
			continue;
		}
		if (const ADabdabaCharacter* Body = Other->GetDabdabaCharacter())
		{
			Join.Validation.SavedState = BuildCharacterState(*Body, *OtherState);
			Join.Validation.TotalXp = OtherState->GetProgression()->GetTotalXp();
			Join.Validation.Profile.CivicReputation = OtherState->GetProfile().CivicReputation;
			Join.Validation.Profile.StreetReputation = OtherState->GetProfile().StreetReputation;
			Join.Validation.bFirstJoin = false;
		}
		Kick(Other, LOCTEXT("Replaced", "You joined from another connection."));
		return;
	}
}

void ADabdabaGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	FPendingJoin Join;
	ADabdabaPlayerState* PlayerState = NewPlayer ? NewPlayer->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	if (!PlayerState || !Joining.RemoveAndCopyValue(NewPlayer, Join))
	{
		Super::HandleStartingNewPlayer_Implementation(NewPlayer);
		return;
	}
	const bool bReturning = ReturningPlayers.Remove(NewPlayer) > 0;
	EDabdabaSpawnPlace Place = DecideSpawnPlace(Join.Validation, bReturning);
	FTransform Spawn;
	if (FindSpawnTransform(Join, Place, Spawn))
	{
		RestartPlayerAtTransform(NewPlayer, Spawn);
	}
	else
	{
		RestartPlayer(NewPlayer);
	}

	ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(NewPlayer->GetPawn());
	if (!Character)
	{
		UE_LOG(LogDabdabaNet, Error, TEXT("No body could be spawned for %s."), *PlayerState->GetCharacterId());
		return;
	}
	LoadCharacter(*Character, *PlayerState, Join);
	if (Character->GetInjuries()->NeedsHospitalOnJoin())
	{
		Character->GetInjuries()->CompleteHospitalTreatment();
	}
	UE_LOG(LogDabdabaNet, Log, TEXT("%s joined at %s."), *PlayerState->GetCharacterId(), *UEnum::GetValueAsString(Place));
	OnPlayerReady.Broadcast(Character, Join.Payload);
}

void ADabdabaGameMode::LoadCharacter(ADabdabaCharacter& Character, ADabdabaPlayerState& PlayerState, const FPendingJoin& Join) const
{
	const FDabdabaSessionValidation& Validation = Join.Validation;
	PlayerState.GetProgression()->Initialise(Validation.TotalXp, Validation.Profile.CivicReputation, Validation.Profile.StreetReputation);

	// The face comes from the creator; the outfit from the last save. Someone else's appearance cannot be sent here:
	// both come from Nakama. Anything not owned is taken off.
	FDabdabaAppearance Look = Validation.Appearance.IsValid()
		? UDabdabaAppearanceLibrary::FromJson(*Validation.Appearance)
		: UDabdabaAppearanceLibrary::MakeRandomAppearance(this, static_cast<int32>(GetTypeHash(PlayerState.GetNakamaUserId())));
	const TSharedPtr<FJsonObject>& State = Validation.SavedState;
	if (State.IsValid())
	{
		if (const TSharedPtr<FJsonObject> Worn = DabdabaBackendJson::GetObject(*State, TEXT("appearance")))
		{
			Look.Clothing = UDabdabaAppearanceLibrary::FromJson(*Worn).Clothing;
			if (!Validation.bWardrobeKnown)
			{
				// The server itself checked ownership when each saved item was put on.
				PlayerState.SetWardrobe(Look.Clothing.FilterByPredicate([](const FName& Item) { return !Item.IsNone(); }));
			}
		}
		if (const TSharedPtr<FJsonObject> Skills = DabdabaBackendJson::GetObject(*State, TEXT("skills")))
		{
			PlayerState.GetProgression()->LoadSkills(*Skills);
		}
		if (const TSharedPtr<FJsonObject> Needs = DabdabaBackendJson::GetObject(*State, TEXT("needs")))
		{
			Character.GetNeeds()->LoadState(*Needs);
		}
		if (const TSharedPtr<FJsonObject> Injuries = DabdabaBackendJson::GetObject(*State, TEXT("injuries")))
		{
			Character.GetInjuries()->LoadState(*Injuries);
		}
	}
	for (FName& Item : Look.Clothing)
	{
		if (!Item.IsNone() && !PlayerState.OwnsClothing(Item))
		{
			Item = FName();
		}
	}
	Character.GetAppearance()->SetAppearance(Look);
}

// --- Spawning ---

EDabdabaSpawnPlace ADabdabaGameMode::DecideSpawnPlace(const FDabdabaSessionValidation& Validation, bool bReturningFromHistory)
{
	if (Validation.bFirstJoin || !Validation.SavedState.IsValid())
	{
		return EDabdabaSpawnPlace::Station;
	}
	const TSharedPtr<FJsonObject> Injuries = DabdabaBackendJson::GetObject(*Validation.SavedState, TEXT("injuries"));
	if (Injuries.IsValid() && DabdabaBackendJson::GetBool(*Injuries, TEXT("collapsed")))
	{
		return EDabdabaSpawnPlace::Hospital;
	}
	const bool bHasPosition = DabdabaBackendJson::GetObject(*Validation.SavedState, TEXT("position")).IsValid();
	if (bReturningFromHistory && bHasPosition)
	{
		return EDabdabaSpawnPlace::LastPosition;
	}
	if (!Validation.HomeId.IsEmpty())
	{
		return EDabdabaSpawnPlace::Home;
	}
	return bHasPosition ? EDabdabaSpawnPlace::LastPosition : EDabdabaSpawnPlace::Station;
}

AActor* ADabdabaGameMode::FindStart(FName Tag) const
{
	TArray<APlayerStart*> Free;
	TArray<APlayerStart*> All;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (It->PlayerStartTag != Tag)
		{
			continue;
		}
		All.Add(*It);
		bool bOccupied = false;
		for (TActorIterator<ADabdabaCharacter> Body(GetWorld()); Body && !bOccupied; ++Body)
		{
			bOccupied = FVector::DistSquared(Body->GetActorLocation(), It->GetActorLocation()) < FMath::Square(150.0);
		}
		if (!bOccupied)
		{
			Free.Add(*It);
		}
	}
	const TArray<APlayerStart*>& Choice = Free.IsEmpty() ? All : Free;
	return Choice.IsEmpty() ? nullptr : Choice[FMath::RandRange(0, Choice.Num() - 1)];
}

bool ADabdabaGameMode::FindSpawnTransform(const FPendingJoin& Join, EDabdabaSpawnPlace& InOutPlace, FTransform& OutTransform) const
{
	const UDabdabaNetSettings* Settings = GetDefault<UDabdabaNetSettings>();
	const TSharedPtr<FJsonObject>& State = Join.Validation.SavedState;
	const TSharedPtr<FJsonObject> Position = State.IsValid() ? DabdabaBackendJson::GetObject(*State, TEXT("position")) : nullptr;

	if (InOutPlace == EDabdabaSpawnPlace::Home)
	{
		if (const AActor* Home = FindStart(FName(*(Settings->HomeStartPrefix + Join.Validation.HomeId))))
		{
			OutTransform = Home->GetActorTransform();
			return true;
		}
		UE_LOG(LogDabdabaNet, Warning, TEXT("No player start for home %s."), *Join.Validation.HomeId);
		InOutPlace = EDabdabaSpawnPlace::LastPosition;
	}
	if (InOutPlace == EDabdabaSpawnPlace::LastPosition)
	{
		if (Position.IsValid() && DabdabaBackendJson::ReadTransform(*Position, OutTransform) && IsUsablePosition(OutTransform))
		{
			return true;
		}
		InOutPlace = EDabdabaSpawnPlace::Station;
	}
	const FName Tag = InOutPlace == EDabdabaSpawnPlace::Hospital ? Settings->HospitalStartTag : Settings->StationStartTag;
	if (const AActor* Start = FindStart(Tag))
	{
		OutTransform = Start->GetActorTransform();
		return true;
	}
	UE_LOG(LogDabdabaNet, Error, TEXT("The map has no player start tagged %s."), *Tag.ToString());
	return false;
}

void ADabdabaGameMode::RespawnAtHospital(AController* Controller)
{
	if (!Controller)
	{
		return;
	}
	const ADabdabaPlayerController* PlayerController = Cast<ADabdabaPlayerController>(Controller);
	ADabdabaCharacter* Character = PlayerController ? PlayerController->GetDabdabaCharacter() : Cast<ADabdabaCharacter>(Controller->GetPawn());
	const AActor* Bed = FindStart(GetDefault<UDabdabaNetSettings>()->HospitalStartTag);
	if (!Bed)
	{
		UE_LOG(LogDabdabaNet, Error, TEXT("The map has no player start tagged %s; treating the player where they are."), *GetDefault<UDabdabaNetSettings>()->HospitalStartTag.ToString());
	}
	if (!Character)
	{
		RestartPlayerAtTransform(Controller, Bed ? Bed->GetActorTransform() : FTransform::Identity);
		Character = Cast<ADabdabaCharacter>(Controller->GetPawn());
		if (!Character)
		{
			UE_LOG(LogDabdabaNet, Error, TEXT("No body could be spawned at the hospital for %s."), *GetNameSafe(Controller));
			return;
		}
	}
	if (Character->GetCurrentVehicle())
	{
		Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Character->SetCurrentVehicle(nullptr);
	}
	if (Controller->GetPawn() != Character)
	{
		Controller->Possess(Character);
	}
	if (Bed)
	{
		Character->TeleportTo(Bed->GetActorLocation(), Bed->GetActorRotation(), false, true);
		Controller->SetControlRotation(Bed->GetActorRotation());
		Controller->ClientSetRotation(Bed->GetActorRotation());
	}
	Character->GetInjuries()->CompleteHospitalTreatment();
	SaveCharacter(Character);
}

// --- Running ---

void ADabdabaGameMode::Kick(AController* Controller, const FText& Reason) const
{
	APlayerController* PlayerController = Cast<APlayerController>(Controller);
	if (PlayerController && GameSession)
	{
		GameSession->KickPlayer(PlayerController, Reason);
	}
}

void ADabdabaGameMode::HandleMovementViolation(AController* Controller, float Score, int32 Violations)
{
	const ADabdabaPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	UE_LOG(LogDabdabaNet, Warning, TEXT("Impossible movement by %s: score %.1f after %d violations."), PlayerState ? *PlayerState->GetCharacterId() : TEXT("unknown"), Score, Violations);
	Kick(Controller, LOCTEXT("Movement", "You were disconnected because your movement did not match the server."));
}

TSharedRef<FJsonObject> ADabdabaGameMode::BuildCharacterState(const ADabdabaCharacter& Character, const ADabdabaPlayerState& PlayerState)
{
	const UDabdabaProgressionComponent& Progression = *PlayerState.GetProgression();
	const TSharedRef<FJsonObject> State = MakeShared<FJsonObject>();
	State->SetNumberField(TEXT("version"), 1);
	State->SetNumberField(TEXT("level"), Progression.GetLevel());
	State->SetNumberField(TEXT("xp"), static_cast<double>(Progression.GetTotalXp()));
	const TSharedRef<FJsonObject> Reputation = MakeShared<FJsonObject>();
	Reputation->SetNumberField(TEXT("civic"), Progression.GetReputation(EDabdabaReputationAxis::Civic));
	Reputation->SetNumberField(TEXT("street"), Progression.GetReputation(EDabdabaReputationAxis::Street));
	State->SetObjectField(TEXT("reputation"), Reputation);
	State->SetObjectField(TEXT("skills"), Progression.SaveSkills());
	State->SetObjectField(TEXT("needs"), Character.GetNeeds()->SaveState());
	State->SetObjectField(TEXT("injuries"), Character.GetInjuries()->SaveState());
	State->SetObjectField(TEXT("position"), DabdabaBackendJson::WriteTransform(Character.GetActorTransform()));
	State->SetObjectField(TEXT("appearance"), UDabdabaAppearanceLibrary::ToJson(Character.GetAppearance()->GetAppearance()));
	return State;
}

void ADabdabaGameMode::SaveCharacter(const ADabdabaCharacter* Character)
{
	const ADabdabaPlayerState* PlayerState = Character ? Character->GetDabdabaPlayerState() : nullptr;
	UDabdabaServerBackendSubsystem* Backend = GetServerBackend(GetWorld());
	if (!PlayerState || !Backend || !Backend->IsConfigured() || PlayerState->GetCharacterId().IsEmpty())
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	const FString CharacterId = PlayerState->GetCharacterId();
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	Payload->SetObjectField(TEXT("state"), BuildCharacterState(*Character, *PlayerState));
	Backend->CallServerRpc(TEXT("srv_character_save"), Payload, FDabdabaRpcComplete::CreateLambda([CharacterId](const FDabdabaRpcResult& Result)
	{
		if (!Result.bOk)
		{
			UE_LOG(LogDabdabaNet, Error, TEXT("Saving %s failed: %s"), *CharacterId, *Result.Reason);
		}
	}));
}

void ADabdabaGameMode::SaveAll()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (const ADabdabaPlayerController* Controller = Cast<ADabdabaPlayerController>(It->Get()))
		{
			SaveCharacter(Controller->GetDabdabaCharacter());
		}
	}
}

void ADabdabaGameMode::SendHeartbeats()
{
	UDabdabaServerBackendSubsystem* Backend = GetServerBackend(GetWorld());
	if (!Backend || !Backend->IsConfigured())
	{
		return;
	}
	const int32 Interval = FMath::Clamp(FMath::RoundToInt32(GetDefault<UDabdabaNetSettings>()->HeartbeatIntervalSeconds), 1, 300);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ADabdabaPlayerState* PlayerState = It->IsValid() ? (*It)->GetPlayerState<ADabdabaPlayerState>() : nullptr;
		if (!PlayerState || PlayerState->GetNakamaUserId().IsEmpty())
		{
			continue;
		}
		const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
		Payload->SetStringField(TEXT("user_id"), PlayerState->GetNakamaUserId());
		Payload->SetNumberField(TEXT("seconds"), Interval);
		TWeakObjectPtr<ADabdabaGameMode> WeakThis(this);
		TWeakObjectPtr<ADabdabaPlayerState> WeakState(PlayerState);
		Backend->CallServerRpc(TEXT("srv_playtime_heartbeat"), Payload, FDabdabaRpcComplete::CreateLambda([WeakThis, WeakState, Interval](const FDabdabaRpcResult& Result)
		{
			const ADabdabaGameMode* Self = WeakThis.Get();
			ADabdabaPlayerState* State = WeakState.Get();
			if (!Self || !State || !Result.bOk || !Result.Payload.IsValid())
			{
				return;
			}
			if (DabdabaBackendJson::GetBool(*Result.Payload, TEXT("limit_reached")))
			{
				Self->Kick(State->GetOwningController(), DescribeRefusal(TEXT("playtime_limit_reached")));
				return;
			}
			// Protection is counted in played time by Nakama, so its answer replaces the local estimate.
			const int64 Now = ServerNow(Self->GetWorld());
			FDabdabaPlayerProfile Profile = State->GetProfile();
			const bool bStillNew = DabdabaBackendJson::GetBool(*Result.Payload, TEXT("new_player"));
			const int64 Until = bStillNew ? FMath::Max(Profile.NewPlayerUntilUnix, Now + 3 * Interval) : 0;
			if (Until != Profile.NewPlayerUntilUnix)
			{
				Profile.NewPlayerUntilUnix = Until;
				State->SetProfile(Profile);
			}
		}));
	}
}

void ADabdabaGameMode::PollModeration()
{
	UDabdabaServerBackendSubsystem* Backend = GetServerBackend(GetWorld());
	TArray<TSharedPtr<FJsonValue>> UserIds;
	TArray<TSharedPtr<FJsonValue>> CharacterIds;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const ADabdabaPlayerState* PlayerState = It->IsValid() ? (*It)->GetPlayerState<ADabdabaPlayerState>() : nullptr;
		if (PlayerState && !PlayerState->GetNakamaUserId().IsEmpty())
		{
			UserIds.Add(MakeShared<FJsonValueString>(PlayerState->GetNakamaUserId()));
			if (!PlayerState->GetCharacterId().IsEmpty())
			{
				CharacterIds.Add(MakeShared<FJsonValueString>(PlayerState->GetCharacterId()));
			}
		}
	}
	if (!Backend || !Backend->IsConfigured() || UserIds.Num() == 0)
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetArrayField(TEXT("user_ids"), UserIds);
	Payload->SetArrayField(TEXT("character_ids"), CharacterIds);
	Backend->CallServerRpc(TEXT("srv_moderation_poll"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		const TArray<TSharedPtr<FJsonValue>>* Players = nullptr;
		if (!Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetArrayField(TEXT("players"), Players))
		{
			return;
		}
		TMap<FString, ADabdabaPlayerState*> Online;
		TMap<FString, ADabdabaPlayerState*> ByCharacter;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (ADabdabaPlayerState* PlayerState = It->IsValid() ? (*It)->GetPlayerState<ADabdabaPlayerState>() : nullptr)
			{
				Online.Add(PlayerState->GetNakamaUserId(), PlayerState);
				ByCharacter.Add(PlayerState->GetCharacterId(), PlayerState);
			}
		}
		for (const TSharedPtr<FJsonValue>& Value : *Players)
		{
			const TSharedPtr<FJsonObject>* Row = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Row))
			{
				continue;
			}
			ADabdabaPlayerState* State = Online.FindRef(DabdabaBackendJson::GetString(**Row, TEXT("user_id")));
			if (!State)
			{
				continue;
			}
			if (DabdabaBackendJson::GetBool(**Row, TEXT("kick")))
			{
				const FString Code = DabdabaBackendJson::GetString(**Row, TEXT("reason"));
				if (Code == TEXT("below_minimum_age"))
				{
					Kick(State->GetOwningController(), DescribeRefusal(Code));
					continue;
				}
				const FText Reason = FText::FromString(Code);
				Kick(State->GetOwningController(), DabdabaBackendJson::GetBool(**Row, TEXT("banned"))
					? FText::Format(LOCTEXT("Banned", "Your account is banned. Reason: {0}"), Reason)
					: FText::Format(LOCTEXT("Kicked", "A moderator removed you from the server. Reason: {0}"), Reason));
				continue;
			}
			FDabdabaPlayerProfile Profile = State->GetProfile();
			const bool bMuted = DabdabaBackendJson::GetBool(**Row, TEXT("muted"));
			const bool bShadowMuted = DabdabaBackendJson::GetBool(**Row, TEXT("shadow_muted"));
			const bool bVoice = DabdabaBackendJson::GetBool(**Row, TEXT("voice_eligible"));
			if (Profile.bTextMuted != bMuted || Profile.bVoiceShadowMuted != bShadowMuted || Profile.bVoiceEligible != bVoice)
			{
				Profile.bVoiceEligible = bVoice;
				Profile.bTextMuted = bMuted;
				Profile.bVoiceShadowMuted = bShadowMuted;
				State->SetProfile(Profile);
				if (UDabdabaVoiceStateComponent* Voice = UDabdabaVoiceStateComponent::Get(State))
				{
					Voice->SyncWithProfile();
				}
			}
		}
		// Leaders promote, demote and remove members from their phones, straight in Nakama.
		const TArray<TSharedPtr<FJsonValue>>* Factions = nullptr;
		if (!Result.Payload->TryGetArrayField(TEXT("factions"), Factions))
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Factions)
		{
			const TSharedPtr<FJsonObject>* Row = nullptr;
			ADabdabaPlayerState* State = Value.IsValid() && Value->TryGetObject(Row) ? ByCharacter.FindRef(DabdabaBackendJson::GetString(**Row, TEXT("character_id"))) : nullptr;
			if (!State)
			{
				continue;
			}
			FDabdabaPlayerProfile Profile = State->GetProfile();
			const EDabdabaFaction Faction = DabdabaBackendJson::ParseFaction(DabdabaBackendJson::GetString(**Row, TEXT("faction_id")));
			const int32 Rank = static_cast<int32>(FMath::Clamp<int64>(DabdabaBackendJson::GetInt64(**Row, TEXT("rank")), 0, 10));
			if (Profile.Faction == Faction && Profile.FactionRank == Rank)
			{
				continue;
			}
			Profile.Faction = Faction;
			Profile.FactionRank = Rank;
			State->SetProfile(Profile);
			if (UDabdabaFactionComponent* Component = UDabdabaFactionComponent::Get(State))
			{
				Component->RefreshFromProfile();
			}
			DabdabaGameplay::Notify(State->GetPawn(), TEXT("Faction"), LOCTEXT("FactionTitle", "Faction"), Faction == EDabdabaFaction::None
				? LOCTEXT("FactionRemoved", "You are no longer a member of your faction.")
				: FText::Format(LOCTEXT("FactionRank", "Your faction rank is now {0}."), Rank));
		}
	}));
}

#undef LOCTEXT_NAMESPACE
