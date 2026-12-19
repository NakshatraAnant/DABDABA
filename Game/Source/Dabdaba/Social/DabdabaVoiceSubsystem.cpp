// Copyright DABDABA. All rights reserved.

#include "Social/DabdabaVoiceSubsystem.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Net/DabdabaPlayerState.h"
#include "Rules/VoiceRules.h"
#include "Social/DabdabaSafetySubsystem.h"
#include "Social/DabdabaSocialComponent.h"
#include "Social/DabdabaVoiceStateComponent.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

#if PLATFORM_ANDROID
#include "AndroidPermissionFunctionLibrary.h"
#endif

namespace
{
	const TCHAR* VoiceSlot = TEXT("DabdabaVoice");
	/** Between tries while the voice service or the room is not available. */
	constexpr float RetrySeconds = 60.f;
	const TCHAR* RecordAudioPermission = TEXT("android.permission.RECORD_AUDIO");
}

bool UDabdabaVoiceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UDabdabaVoiceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (const UDabdabaVoiceSave* Saved = Cast<UDabdabaVoiceSave>(UGameplayStatics::LoadGameFromSlot(VoiceSlot, 0)))
	{
		bEnabled = Saved->bEnabled;
		bPushToTalk = Saved->bPushToTalk;
		Volume = FMath::Clamp(Saved->Volume, 0.f, 1.f);
	}
	if (const TSharedPtr<FDabdabaEosVoiceProvider> Eos = FDabdabaEosVoiceProvider::Create())
	{
		Provider = Eos;
	}
	else
	{
		Provider = MakeShared<FDabdabaNullVoiceProvider>();
	}
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UDabdabaVoiceSubsystem::Tick), 0.1f);
}

void UDabdabaVoiceSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	if (Provider.IsValid())
	{
		Provider->Leave();
		Provider.Reset();
	}
	Super::Deinitialize();
}

FName UDabdabaVoiceSubsystem::GetStatusKey(EDabdabaVoiceStatus InStatus)
{
	switch (InStatus)
	{
	case EDabdabaVoiceStatus::Available: return TEXT("Voice.Status.Available");
	case EDabdabaVoiceStatus::TurnedOff: return TEXT("Voice.Status.TurnedOff");
	case EDabdabaVoiceStatus::NoMicrophone: return TEXT("Voice.Status.NoMicrophone");
	case EDabdabaVoiceStatus::NotConnected: return TEXT("Voice.Status.NotConnected");
	default: return TEXT("Voice.Status.NeedsAgeCheck");
	}
}

bool UDabdabaVoiceSubsystem::HasMicrophonePermission() const
{
#if PLATFORM_ANDROID
	return UAndroidPermissionFunctionLibrary::CheckPermission(RecordAudioPermission);
#else
	return true;
#endif
}

void UDabdabaVoiceSubsystem::SetRoomAccess(const FDabdabaVoiceRoomAccess& Access)
{
	if (!Provider.IsValid())
	{
		return;
	}
	if (!Access.IsValid())
	{
		Provider->Leave();
		return;
	}
	if (!bEnabled)
	{
		return; // turned off while the server was answering
	}
	Provider->Join(Access);
}

void UDabdabaVoiceSubsystem::SeekRoom(float DeltaSeconds)
{
	SecondsToNextTry -= DeltaSeconds;
	if (bSigningIn || SecondsToNextTry > 0.f || Provider->IsConnected())
	{
		return;
	}
	if (!HasMicrophonePermission())
	{
#if PLATFORM_ANDROID
		// Asked once, and only of a player who can really use voice.
		if (!bMicrophoneAsked)
		{
			bMicrophoneAsked = true;
			UAndroidPermissionFunctionLibrary::AcquirePermissions({RecordAudioPermission});
		}
#endif
		return;
	}
	const UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	if (!Backend || Backend->GetSession().Token.IsEmpty())
	{
		return;
	}
	SecondsToNextTry = RetrySeconds;
	bSigningIn = true;
	const TWeakObjectPtr<UDabdabaVoiceSubsystem> WeakThis(this);
	Provider->SignIn(Backend->GetSession().Token, [WeakThis](bool bOk)
	{
		UDabdabaVoiceSubsystem* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bSigningIn = false;
		const UWorld* World = Self->GetGameInstance()->GetWorld();
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		if (UDabdabaVoiceStateComponent* State = bOk && Self->bEnabled && Controller ? UDabdabaVoiceStateComponent::Get(Controller->PlayerState) : nullptr)
		{
			State->ServerRequestRoom();
		}
	});
}

void UDabdabaVoiceSubsystem::SetMode(EDabdabaVoiceMode Mode)
{
	LocalMode = Mode;
	const UWorld* World = GetGameInstance()->GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (UDabdabaVoiceStateComponent* State = Controller ? UDabdabaVoiceStateComponent::Get(Controller->PlayerState) : nullptr)
	{
		State->ServerSetMode(Mode);
	}
}

void UDabdabaVoiceSubsystem::CycleMode()
{
	SetMode(static_cast<EDabdabaVoiceMode>((static_cast<int32>(LocalMode) + 1) % 3));
}

void UDabdabaVoiceSubsystem::SetEnabled(bool bInEnabled)
{
	bEnabled = bInEnabled;
	SecondsToNextTry = 0.f;
	if (!bEnabled && Provider.IsValid())
	{
		Provider->Leave();
	}
	Persist();
}

void UDabdabaVoiceSubsystem::SetPushToTalk(bool bInPushToTalk)
{
	bPushToTalk = bInPushToTalk;
	Persist();
}

void UDabdabaVoiceSubsystem::SetVolume(float InVolume)
{
	Volume = FMath::Clamp(InVolume, 0.f, 1.f);
	Persist();
}

void UDabdabaVoiceSubsystem::Persist() const
{
	UDabdabaVoiceSave* Data = Cast<UDabdabaVoiceSave>(UGameplayStatics::CreateSaveGameObject(UDabdabaVoiceSave::StaticClass()));
	Data->bEnabled = bEnabled;
	Data->bPushToTalk = bPushToTalk;
	Data->Volume = Volume;
	UGameplayStatics::SaveGameToSlot(Data, VoiceSlot, 0);
}

bool UDabdabaVoiceSubsystem::Tick(float DeltaSeconds)
{
	const UWorld* World = GetGameInstance()->GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const ADabdabaPlayerState* Mine = Controller ? Controller->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	const bool bAdult = Mine && Mine->GetProfile().bVoiceEligible;

	using dabdaba::rules::EVoiceAvailability;
	const EVoiceAvailability Availability = dabdaba::rules::LocalVoiceAvailability(bAdult, bEnabled, !bAdult || HasMicrophonePermission());
	EDabdabaVoiceStatus NewStatus = EDabdabaVoiceStatus::NoMicrophone;
	if (Availability == EVoiceAvailability::Available)
	{
		NewStatus = Provider->IsConnected() ? EDabdabaVoiceStatus::Available : EDabdabaVoiceStatus::NotConnected;
	}
	else if (Availability == EVoiceAvailability::NotVerifiedAdult)
	{
		NewStatus = EDabdabaVoiceStatus::NeedsAgeCheck;
	}
	else if (Availability == EVoiceAvailability::DisabledInSettings)
	{
		NewStatus = EDabdabaVoiceStatus::TurnedOff;
	}
	if (NewStatus != Status)
	{
		Status = NewStatus;
		OnStatusChanged.Broadcast(Status);
	}

	if (Availability == EVoiceAvailability::Available || Availability == EVoiceAvailability::NoMicrophonePermission)
	{
		SeekRoom(DeltaSeconds);
	}

	const dabdaba::rules::FTransmitDecision Transmit = dabdaba::rules::DecideTransmit(Availability, bPushToTalk, bTalkHeld,
		Provider->IsLocalMicActive(), Mine && Mine->GetProfile().bVoiceShadowMuted);
	bShowTalking = Transmit.bShowTalking && Status == EDabdabaVoiceStatus::Available;
	Provider->SetTransmitting(Transmit.bSendAudio);

	AudibleSpeakers.Reset();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	const UDabdabaSafetySubsystem* Safety = GetGameInstance()->GetSubsystem<UDabdabaSafetySubsystem>();
	const APawn* MyPawn = Controller ? Controller->GetPawn() : nullptr;
	if (GameState && Mine && MyPawn)
	{
		TArray<TPair<double, FString>> Heard;
		for (const APlayerState* Other : GameState->PlayerArray)
		{
			const ADabdabaPlayerState* Peer = Cast<ADabdabaPlayerState>(Other);
			const UDabdabaVoiceStateComponent* Voice = UDabdabaVoiceStateComponent::Get(Peer);
			if (!Voice || Peer == Mine || Voice->GetParticipantId().IsEmpty())
			{
				continue;
			}
			dabdaba::rules::FVoiceListener Listener;
			Listener.bVerifiedAdult = bAdult;
			Listener.bVoiceEnabled = bEnabled;
			Listener.bMutedSpeaker = Safety && Safety->IsVoiceMuted(Peer->GetNakamaUserId());
			Listener.bBlocked = Safety && Safety->IsBlocked(Peer->GetNakamaUserId());
			Listener.VoiceVolume = Volume;
			dabdaba::rules::FVoicePeer Speaker;
			// The server publishes a participant id only for voice-eligible adults.
			Speaker.bVerifiedAdult = true;
			Speaker.Mode = static_cast<dabdaba::rules::EVoiceMode>(Voice->GetMode());
			const APawn* PeerPawn = Peer->GetPawn();
			const double Distance = PeerPawn ? FVector::Dist(MyPawn->GetActorLocation(), PeerPawn->GetActorLocation()) * 0.01 : 1e6;
			const double Gain = dabdaba::rules::ListenerGain(Listener, Speaker, Distance);
			Provider->SetParticipantGain(Voice->GetParticipantId(), static_cast<float>(Gain));
			if (Gain > 0.0 && Provider->IsParticipantTalking(Voice->GetParticipantId()))
			{
				Heard.Emplace(Distance, Peer->GetNakamaUserId());
			}
		}
		Heard.Sort([](const TPair<double, FString>& A, const TPair<double, FString>& B) { return A.Key < B.Key; });
		for (const TPair<double, FString>& Item : Heard)
		{
			AudibleSpeakers.Add(Item.Value);
		}
	}
	if (UDabdabaSocialComponent* Social = UDabdabaSocialComponent::GetLocal(World))
	{
		// Talking face to face counts as an interaction, the same as typing.
		if (Transmit.bSendAudio)
		{
			Social->NoteSpoke();
		}
		for (const FString& Speaker : AudibleSpeakers)
		{
			Social->NoteHeard(Speaker);
		}
	}
	ApplyDuck(DeltaSeconds);
	return true;
}

void UDabdabaVoiceSubsystem::ApplyDuck(float DeltaSeconds)
{
	const double Target = dabdaba::rules::TargetDuckVolume(AudibleSpeakers.Num() > 0);
	const double Next = dabdaba::rules::StepDuckVolume(DuckVolume, Target, DeltaSeconds);
	const bool bActive = Next < 0.999;
	if (FMath::IsNearlyEqual(Next, DuckVolume, 0.001) && bActive == bDuckApplied)
	{
		return;
	}
	DuckVolume = Next;
	const UDabdabaVoiceSettings* Settings = GetDefault<UDabdabaVoiceSettings>();
	UWorld* World = GetGameInstance()->GetWorld();
	if (!World || Settings->DuckMix.IsNull())
	{
		return;
	}
	USoundMix* Mix = Settings->DuckMix.LoadSynchronous();
	if (!Mix)
	{
		return;
	}
	if (bActive && !bDuckApplied)
	{
		UGameplayStatics::PushSoundMixModifier(World, Mix);
	}
	for (const TSoftObjectPtr<USoundClass>& SoundClass : Settings->DuckedClasses)
	{
		if (USoundClass* Loaded = SoundClass.LoadSynchronous())
		{
			UGameplayStatics::SetSoundMixClassOverride(World, Mix, Loaded, static_cast<float>(DuckVolume), 1.f, 0.f, true);
		}
	}
	if (!bActive && bDuckApplied)
	{
		UGameplayStatics::PopSoundMixModifier(World, Mix);
	}
	bDuckApplied = bActive;
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaVoiceStatusCommand(TEXT("Dabdaba.Social.Voice"), TEXT("Dabdaba.Social.Voice - prints the voice status and why"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>&, UWorld* World)
	{
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		if (const UDabdabaVoiceSubsystem* Voice = GameInstance ? GameInstance->GetSubsystem<UDabdabaVoiceSubsystem>() : nullptr)
		{
			UE_LOG(LogDabdabaSocial, Display, TEXT("Voice: %s, %d audible"), *UDabdabaVoiceSubsystem::GetStatusKey(Voice->GetStatus()).ToString(), Voice->GetAudibleSpeakers().Num());
		}
	}));
#endif
