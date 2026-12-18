// Copyright Bharat project. All rights reserved.

#include "Net/BharatGameMode.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatServerBackendSubsystem.h"
#include "Character/BharatAppearance.h"
#include "Character/BharatCharacter.h"
#include "Character/BharatCharacterData.h"
#include "Character/BharatCharacterMovementComponent.h"
#include "Character/BharatInjuryComponent.h"
#include "Character/BharatNeedsComponent.h"
#include "Character/BharatProgressionComponent.h"
#include "Core/BharatTimeSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/BharatGameState.h"
#include "Net/BharatNetSettings.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "BharatGameMode"

namespace
{
	/** How long an accepted player may take from validation to joining (slow phones load the map in between). */
	constexpr double AcceptedJoinLifetime = 180.0;

	/** A moderator's kick or mute takes effect within this time. */
	constexpr float ModerationPollSeconds = 10.f;

	UBharatServerBackendSubsystem* GetServerBackend(const UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;
	}

	int64 ServerNow(const UWorld* World)
	{
		const UBharatTimeSubsystem* Time = World ? World->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
		return Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
	}

	bool IsUsablePosition(const FTransform& Transform)
	{
		const FVector Location = Transform.GetLocation();
		return !Transform.ContainsNaN() && !Location.IsNearlyZero(1.0) && Location.GetAbsMax() < 1.0e8;
	}
}

ABharatGameMode::ABharatGameMode()
{
	DefaultPawnClass = ABharatCharacter::StaticClass();
	PlayerControllerClass = ABharatPlayerController::StaticClass();
	PlayerStateClass = ABharatPlayerState::StaticClass();
	GameStateClass = ABharatGameState::StaticClass();
	bUseSeamlessTravel = false;
}

void ABharatGameMode::BeginPlay()
{
	Super::BeginPlay();
	const UBharatNetSettings* Settings = GetDefault<UBharatNetSettings>();
	GetWorldTimerManager().SetTimer(SaveTimer, this, &ABharatGameMode::SaveAll, Settings->SaveIntervalSeconds, true);
	GetWorldTimerManager().SetTimer(HeartbeatTimer, this, &ABharatGameMode::SendHeartbeats, Settings->HeartbeatIntervalSeconds, true);
	GetWorldTimerManager().SetTimer(ModerationTimer, this, &ABharatGameMode::PollModeration, ModerationPollSeconds, true);
}

void ABharatGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Server shutdown (update, restart): the backend subsystem outlives the world and sends these before exit.
	SaveAll();
	GetWorldTimerManager().ClearAllTimersForObject(this);
	Super::EndPlay(EndPlayReason);
}

// --- Joining ---

FString ABharatGameMode::JoinKey(const FString& Options)
{
	return UGameplayStatics::ParseOption(Options, TEXT("char")) + TEXT(":") + UGameplayStatics::ParseOption(Options, TEXT("nk"));
}

bool ABharatGameMode::AllowsUnvalidatedJoin() const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	// Only on a developer's machine: play-in-editor without a local Nakama, or an explicit switch for the lag test.
	const UBharatServerBackendSubsystem* Backend = GetServerBackend(GetWorld());
	return (!Backend || !Backend->IsConfigured()) && (GIsEditor || FParse::Param(FCommandLine::Get(), TEXT("BharatAllowGuests")));
#endif
}

void ABharatGameMode::PreLoginAsync(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, const FOnPreLoginCompleteDelegate& OnComplete)
{
	// The engine's own checks (server full, login errors) and the pre-login event come first.
	FString Error;
	PreLogin(Options, Address, UniqueId, Error);
	if (!Error.IsEmpty() || AllowsUnvalidatedJoin())
	{
		OnComplete.ExecuteIfBound(Error);
		return;
	}

	UBharatServerBackendSubsystem* Backend = GetServerBackend(GetWorld());
	const FString Token = UGameplayStatics::ParseOption(Options, TEXT("nk"));
	const FString CharacterId = UGameplayStatics::ParseOption(Options, TEXT("char"));
	if (!Backend || !Backend->IsConfigured())
	{
		UE_LOG(LogBharatNet, Error, TEXT("Join refused: BHARAT_NAKAMA_HTTP_KEY is not set on this server."));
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
	TWeakObjectPtr<ABharatGameMode> WeakThis(this);
	FTimerHandle TimeoutHandle;
	GetWorldTimerManager().SetTimer(TimeoutHandle, FTimerDelegate::CreateLambda([OnComplete, bAnswered]()
	{
		if (!*bAnswered)
		{
			*bAnswered = true;
			OnComplete.ExecuteIfBound(DescribeRefusal(TEXT("unavailable")).ToString());
		}
	}), GetDefault<UBharatNetSettings>()->LoginTimeoutSeconds, false);

	Backend->CallServerRpc(TEXT("srv_session_validate"), Payload, FBharatRpcComplete::CreateLambda(
		[WeakThis, Key, bAnswered, TimeoutHandle, OnComplete](const FBharatRpcResult& Result)
	{
		ABharatGameMode* Self = WeakThis.Get();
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
			Join.Validation = BharatBackendJson::ParseSessionValidation(*Result.Payload);
			bAccepted = Join.Validation.bValid;
			Reason = Join.Validation.Reason;
		}
		Join.Payload = Result.Payload;
		Self->FinishValidation(Key, bAccepted ? FString() : DescribeRefusal(Reason).ToString(), MoveTemp(Join), OnComplete);
	}));
}

void ABharatGameMode::FinishValidation(const FString& Key, const FString& Error, FPendingJoin&& Join, const FOnPreLoginCompleteDelegate& OnComplete)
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
		UE_LOG(LogBharatNet, Log, TEXT("Join refused: %s"), *Error);
	}
	OnComplete.ExecuteIfBound(Error);
}

FText ABharatGameMode::DescribeRefusal(const FString& Reason)
{
	if (Reason == TEXT("banned"))
	{
		return LOCTEXT("Banned", "This account is banned. You can appeal from the help page.");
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

FString ABharatGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString EngineError = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	ABharatPlayerState* PlayerState = NewPlayerController ? NewPlayerController->GetPlayerState<ABharatPlayerState>() : nullptr;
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

	FBharatPlayerProfile& Profile = Join.Validation.Profile;
	if (Join.Validation.bNewPlayer)
	{
		const int64 Minutes = BharatCharacterData::GetEconomy(BharatCharacterData::GetContent(this)).NewPlayerProtectionPlaytimeMinutes;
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

void ABharatGameMode::TakeOverFromOldConnection(FPendingJoin& Join, const APlayerController* NewPlayer)
{
	if (Join.Validation.Profile.CharacterId.IsEmpty())
	{
		return;
	}
	// A phone that changed networks reconnects before the old connection times out. The body in the world is newer than
	// the saved state, so the new connection continues from it.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ABharatPlayerController* Other = Cast<ABharatPlayerController>(It->Get());
		const ABharatPlayerState* OtherState = Other && Other != NewPlayer ? Other->GetPlayerState<ABharatPlayerState>() : nullptr;
		if (!OtherState || OtherState->GetCharacterId() != Join.Validation.Profile.CharacterId)
		{
			continue;
		}
		if (const ABharatCharacter* Body = Other->GetBharatCharacter())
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

void ABharatGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	FPendingJoin Join;
	ABharatPlayerState* PlayerState = NewPlayer ? NewPlayer->GetPlayerState<ABharatPlayerState>() : nullptr;
	if (!PlayerState || !Joining.RemoveAndCopyValue(NewPlayer, Join))
	{
		Super::HandleStartingNewPlayer_Implementation(NewPlayer);
		return;
	}
	const bool bReturning = ReturningPlayers.Remove(NewPlayer) > 0;
	EBharatSpawnPlace Place = DecideSpawnPlace(Join.Validation, bReturning);
	FTransform Spawn;
	if (FindSpawnTransform(Join, Place, Spawn))
	{
		RestartPlayerAtTransform(NewPlayer, Spawn);
	}
	else
	{
		RestartPlayer(NewPlayer);
	}

	ABharatCharacter* Character = Cast<ABharatCharacter>(NewPlayer->GetPawn());
	if (!Character)
	{
		UE_LOG(LogBharatNet, Error, TEXT("No body could be spawned for %s."), *PlayerState->GetCharacterId());
		return;
	}
	LoadCharacter(*Character, *PlayerState, Join);
	if (Character->GetInjuries()->NeedsHospitalOnJoin())
	{
		Character->GetInjuries()->CompleteHospitalTreatment();
	}
	UE_LOG(LogBharatNet, Log, TEXT("%s joined at %s."), *PlayerState->GetCharacterId(), *UEnum::GetValueAsString(Place));
	OnPlayerReady.Broadcast(Character, Join.Payload);
}

void ABharatGameMode::LoadCharacter(ABharatCharacter& Character, ABharatPlayerState& PlayerState, const FPendingJoin& Join) const
{
	const FBharatSessionValidation& Validation = Join.Validation;
	PlayerState.GetProgression()->Initialise(Validation.TotalXp, Validation.Profile.CivicReputation, Validation.Profile.StreetReputation);

	// The face comes from the creator; the outfit from the last save. Someone else's appearance cannot be sent here:
	// both come from Nakama. Anything not owned is taken off.
	FBharatAppearance Look = Validation.Appearance.IsValid()
		? UBharatAppearanceLibrary::FromJson(*Validation.Appearance)
		: UBharatAppearanceLibrary::MakeRandomAppearance(this, static_cast<int32>(GetTypeHash(PlayerState.GetNakamaUserId())));
	const TSharedPtr<FJsonObject>& State = Validation.SavedState;
	if (State.IsValid())
	{
		if (const TSharedPtr<FJsonObject> Worn = BharatBackendJson::GetObject(*State, TEXT("appearance")))
		{
			Look.Clothing = UBharatAppearanceLibrary::FromJson(*Worn).Clothing;
			if (!Validation.bWardrobeKnown)
			{
				// The server itself checked ownership when each saved item was put on.
				PlayerState.SetWardrobe(Look.Clothing.FilterByPredicate([](const FName& Item) { return !Item.IsNone(); }));
			}
		}
		if (const TSharedPtr<FJsonObject> Skills = BharatBackendJson::GetObject(*State, TEXT("skills")))
		{
			PlayerState.GetProgression()->LoadSkills(*Skills);
		}
		if (const TSharedPtr<FJsonObject> Needs = BharatBackendJson::GetObject(*State, TEXT("needs")))
		{
			Character.GetNeeds()->LoadState(*Needs);
		}
		if (const TSharedPtr<FJsonObject> Injuries = BharatBackendJson::GetObject(*State, TEXT("injuries")))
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

EBharatSpawnPlace ABharatGameMode::DecideSpawnPlace(const FBharatSessionValidation& Validation, bool bReturningFromHistory)
{
	if (Validation.bFirstJoin || !Validation.SavedState.IsValid())
	{
		return EBharatSpawnPlace::Station;
	}
	const TSharedPtr<FJsonObject> Injuries = BharatBackendJson::GetObject(*Validation.SavedState, TEXT("injuries"));
	if (Injuries.IsValid() && BharatBackendJson::GetBool(*Injuries, TEXT("collapsed")))
	{
		return EBharatSpawnPlace::Hospital;
	}
	const bool bHasPosition = BharatBackendJson::GetObject(*Validation.SavedState, TEXT("position")).IsValid();
	if (bReturningFromHistory && bHasPosition)
	{
		return EBharatSpawnPlace::LastPosition;
	}
	if (!Validation.HomeId.IsEmpty())
	{
		return EBharatSpawnPlace::Home;
	}
	return bHasPosition ? EBharatSpawnPlace::LastPosition : EBharatSpawnPlace::Station;
}

AActor* ABharatGameMode::FindStart(FName Tag) const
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
		for (TActorIterator<ABharatCharacter> Body(GetWorld()); Body && !bOccupied; ++Body)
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

bool ABharatGameMode::FindSpawnTransform(const FPendingJoin& Join, EBharatSpawnPlace& InOutPlace, FTransform& OutTransform) const
{
	const UBharatNetSettings* Settings = GetDefault<UBharatNetSettings>();
	const TSharedPtr<FJsonObject>& State = Join.Validation.SavedState;
	const TSharedPtr<FJsonObject> Position = State.IsValid() ? BharatBackendJson::GetObject(*State, TEXT("position")) : nullptr;

	if (InOutPlace == EBharatSpawnPlace::Home)
	{
		if (const AActor* Home = FindStart(FName(*(Settings->HomeStartPrefix + Join.Validation.HomeId))))
		{
			OutTransform = Home->GetActorTransform();
			return true;
		}
		UE_LOG(LogBharatNet, Warning, TEXT("No player start for home %s."), *Join.Validation.HomeId);
		InOutPlace = EBharatSpawnPlace::LastPosition;
	}
	if (InOutPlace == EBharatSpawnPlace::LastPosition)
	{
		if (Position.IsValid() && BharatBackendJson::ReadTransform(*Position, OutTransform) && IsUsablePosition(OutTransform))
		{
			return true;
		}
		InOutPlace = EBharatSpawnPlace::Station;
	}
	const FName Tag = InOutPlace == EBharatSpawnPlace::Hospital ? Settings->HospitalStartTag : Settings->StationStartTag;
	if (const AActor* Start = FindStart(Tag))
	{
		OutTransform = Start->GetActorTransform();
		return true;
	}
	UE_LOG(LogBharatNet, Error, TEXT("The map has no player start tagged %s."), *Tag.ToString());
	return false;
}

void ABharatGameMode::RespawnAtHospital(AController* Controller)
{
	if (!Controller)
	{
		return;
	}
	const ABharatPlayerController* PlayerController = Cast<ABharatPlayerController>(Controller);
	ABharatCharacter* Character = PlayerController ? PlayerController->GetBharatCharacter() : Cast<ABharatCharacter>(Controller->GetPawn());
	const AActor* Bed = FindStart(GetDefault<UBharatNetSettings>()->HospitalStartTag);
	if (!Bed)
	{
		UE_LOG(LogBharatNet, Error, TEXT("The map has no player start tagged %s; treating the player where they are."), *GetDefault<UBharatNetSettings>()->HospitalStartTag.ToString());
	}
	if (!Character)
	{
		RestartPlayerAtTransform(Controller, Bed ? Bed->GetActorTransform() : FTransform::Identity);
		Character = Cast<ABharatCharacter>(Controller->GetPawn());
		if (!Character)
		{
			UE_LOG(LogBharatNet, Error, TEXT("No body could be spawned at the hospital for %s."), *GetNameSafe(Controller));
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

void ABharatGameMode::Kick(AController* Controller, const FText& Reason) const
{
	APlayerController* PlayerController = Cast<APlayerController>(Controller);
	if (PlayerController && GameSession)
	{
		GameSession->KickPlayer(PlayerController, Reason);
	}
}

void ABharatGameMode::HandleMovementViolation(AController* Controller, float Score, int32 Violations)
{
	const ABharatPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ABharatPlayerState>() : nullptr;
	UE_LOG(LogBharatNet, Warning, TEXT("Impossible movement by %s: score %.1f after %d violations."), PlayerState ? *PlayerState->GetCharacterId() : TEXT("unknown"), Score, Violations);
	Kick(Controller, LOCTEXT("Movement", "You were disconnected because your movement did not match the server."));
}

TSharedRef<FJsonObject> ABharatGameMode::BuildCharacterState(const ABharatCharacter& Character, const ABharatPlayerState& PlayerState)
{
	const UBharatProgressionComponent& Progression = *PlayerState.GetProgression();
	const TSharedRef<FJsonObject> State = MakeShared<FJsonObject>();
	State->SetNumberField(TEXT("version"), 1);
	State->SetNumberField(TEXT("level"), Progression.GetLevel());
	State->SetNumberField(TEXT("xp"), static_cast<double>(Progression.GetTotalXp()));
	const TSharedRef<FJsonObject> Reputation = MakeShared<FJsonObject>();
	Reputation->SetNumberField(TEXT("civic"), Progression.GetReputation(EBharatReputationAxis::Civic));
	Reputation->SetNumberField(TEXT("street"), Progression.GetReputation(EBharatReputationAxis::Street));
	State->SetObjectField(TEXT("reputation"), Reputation);
	State->SetObjectField(TEXT("skills"), Progression.SaveSkills());
	State->SetObjectField(TEXT("needs"), Character.GetNeeds()->SaveState());
	State->SetObjectField(TEXT("injuries"), Character.GetInjuries()->SaveState());
	State->SetObjectField(TEXT("position"), BharatBackendJson::WriteTransform(Character.GetActorTransform()));
	State->SetObjectField(TEXT("appearance"), UBharatAppearanceLibrary::ToJson(Character.GetAppearance()->GetAppearance()));
	return State;
}

void ABharatGameMode::SaveCharacter(const ABharatCharacter* Character)
{
	const ABharatPlayerState* PlayerState = Character ? Character->GetBharatPlayerState() : nullptr;
	UBharatServerBackendSubsystem* Backend = GetServerBackend(GetWorld());
	if (!PlayerState || !Backend || !Backend->IsConfigured() || PlayerState->GetCharacterId().IsEmpty())
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	const FString CharacterId = PlayerState->GetCharacterId();
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	Payload->SetObjectField(TEXT("state"), BuildCharacterState(*Character, *PlayerState));
	Backend->CallServerRpc(TEXT("srv_character_save"), Payload, FBharatRpcComplete::CreateLambda([CharacterId](const FBharatRpcResult& Result)
	{
		if (!Result.bOk)
		{
			UE_LOG(LogBharatNet, Error, TEXT("Saving %s failed: %s"), *CharacterId, *Result.Reason);
		}
	}));
}

void ABharatGameMode::SaveAll()
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (const ABharatPlayerController* Controller = Cast<ABharatPlayerController>(It->Get()))
		{
			SaveCharacter(Controller->GetBharatCharacter());
		}
	}
}

void ABharatGameMode::SendHeartbeats()
{
	UBharatServerBackendSubsystem* Backend = GetServerBackend(GetWorld());
	if (!Backend || !Backend->IsConfigured())
	{
		return;
	}
	const int32 Interval = FMath::Clamp(FMath::RoundToInt32(GetDefault<UBharatNetSettings>()->HeartbeatIntervalSeconds), 1, 300);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ABharatPlayerState* PlayerState = It->IsValid() ? (*It)->GetPlayerState<ABharatPlayerState>() : nullptr;
		if (!PlayerState || PlayerState->GetNakamaUserId().IsEmpty())
		{
			continue;
		}
		const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
		Payload->SetStringField(TEXT("user_id"), PlayerState->GetNakamaUserId());
		Payload->SetNumberField(TEXT("seconds"), Interval);
		TWeakObjectPtr<ABharatGameMode> WeakThis(this);
		TWeakObjectPtr<ABharatPlayerState> WeakState(PlayerState);
		Backend->CallServerRpc(TEXT("srv_playtime_heartbeat"), Payload, FBharatRpcComplete::CreateLambda([WeakThis, WeakState, Interval](const FBharatRpcResult& Result)
		{
			const ABharatGameMode* Self = WeakThis.Get();
			ABharatPlayerState* State = WeakState.Get();
			if (!Self || !State || !Result.bOk || !Result.Payload.IsValid())
			{
				return;
			}
			if (BharatBackendJson::GetBool(*Result.Payload, TEXT("limit_reached")))
			{
				Self->Kick(State->GetOwningController(), DescribeRefusal(TEXT("playtime_limit_reached")));
				return;
			}
			// Protection is counted in played time by Nakama, so its answer replaces the local estimate.
			const int64 Now = ServerNow(Self->GetWorld());
			FBharatPlayerProfile Profile = State->GetProfile();
			const bool bStillNew = BharatBackendJson::GetBool(*Result.Payload, TEXT("new_player"));
			const int64 Until = bStillNew ? FMath::Max(Profile.NewPlayerUntilUnix, Now + 3 * Interval) : 0;
			if (Until != Profile.NewPlayerUntilUnix)
			{
				Profile.NewPlayerUntilUnix = Until;
				State->SetProfile(Profile);
			}
		}));
	}
}

void ABharatGameMode::PollModeration()
{
	UBharatServerBackendSubsystem* Backend = GetServerBackend(GetWorld());
	TArray<TSharedPtr<FJsonValue>> UserIds;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const ABharatPlayerState* PlayerState = It->IsValid() ? (*It)->GetPlayerState<ABharatPlayerState>() : nullptr;
		if (PlayerState && !PlayerState->GetNakamaUserId().IsEmpty())
		{
			UserIds.Add(MakeShared<FJsonValueString>(PlayerState->GetNakamaUserId()));
		}
	}
	if (!Backend || !Backend->IsConfigured() || UserIds.Num() == 0)
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetArrayField(TEXT("user_ids"), UserIds);
	Backend->CallServerRpc(TEXT("srv_moderation_poll"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		const TArray<TSharedPtr<FJsonValue>>* Players = nullptr;
		if (!Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetArrayField(TEXT("players"), Players))
		{
			return;
		}
		TMap<FString, ABharatPlayerState*> Online;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (ABharatPlayerState* PlayerState = It->IsValid() ? (*It)->GetPlayerState<ABharatPlayerState>() : nullptr)
			{
				Online.Add(PlayerState->GetNakamaUserId(), PlayerState);
			}
		}
		for (const TSharedPtr<FJsonValue>& Value : *Players)
		{
			const TSharedPtr<FJsonObject>* Row = nullptr;
			if (!Value.IsValid() || !Value->TryGetObject(Row))
			{
				continue;
			}
			ABharatPlayerState* State = Online.FindRef(BharatBackendJson::GetString(**Row, TEXT("user_id")));
			if (!State)
			{
				continue;
			}
			if (BharatBackendJson::GetBool(**Row, TEXT("kick")))
			{
				const FText Reason = FText::FromString(BharatBackendJson::GetString(**Row, TEXT("reason")));
				Kick(State->GetOwningController(), BharatBackendJson::GetBool(**Row, TEXT("banned"))
					? FText::Format(LOCTEXT("Banned", "Your account is banned. Reason: {0}"), Reason)
					: FText::Format(LOCTEXT("Kicked", "A moderator removed you from the server. Reason: {0}"), Reason));
				continue;
			}
			FBharatPlayerProfile Profile = State->GetProfile();
			const bool bMuted = BharatBackendJson::GetBool(**Row, TEXT("muted"));
			const bool bShadowMuted = BharatBackendJson::GetBool(**Row, TEXT("shadow_muted"));
			if (Profile.bTextMuted != bMuted || Profile.bVoiceShadowMuted != bShadowMuted)
			{
				Profile.bTextMuted = bMuted;
				Profile.bVoiceShadowMuted = bShadowMuted;
				State->SetProfile(Profile);
			}
		}
	}));
}

#undef LOCTEXT_NAMESPACE
