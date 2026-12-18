// Copyright [Working title]. All rights reserved.

#include "Social/BharatVoiceSubsystem.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Net/BharatPlayerState.h"
#include "Rules/VoiceRules.h"
#include "Social/BharatSafetySubsystem.h"
#include "Social/BharatSocialComponent.h"
#include "Social/BharatVoiceStateComponent.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

#if PLATFORM_ANDROID
#include "AndroidPermissionFunctionLibrary.h"
#endif

namespace
{
	const TCHAR* VoiceSlot = TEXT("BharatVoice");
	const TCHAR* RecordAudioPermission = TEXT("android.permission.RECORD_AUDIO");
}

bool UBharatVoiceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UBharatVoiceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (const UBharatVoiceSave* Saved = Cast<UBharatVoiceSave>(UGameplayStatics::LoadGameFromSlot(VoiceSlot, 0)))
	{
		bEnabled = Saved->bEnabled;
		bPushToTalk = Saved->bPushToTalk;
		Volume = FMath::Clamp(Saved->Volume, 0.f, 1.f);
	}
	if (const TSharedPtr<FBharatEosVoiceProvider> Eos = FBharatEosVoiceProvider::Create())
	{
		Provider = Eos;
	}
	else
	{
		Provider = MakeShared<FBharatNullVoiceProvider>();
	}
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBharatVoiceSubsystem::Tick), 0.1f);
}

void UBharatVoiceSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	if (Provider.IsValid())
	{
		Provider->Leave();
		Provider.Reset();
	}
	Super::Deinitialize();
}

FName UBharatVoiceSubsystem::GetStatusKey(EBharatVoiceStatus InStatus)
{
	switch (InStatus)
	{
	case EBharatVoiceStatus::Available: return TEXT("Voice.Status.Available");
	case EBharatVoiceStatus::TurnedOff: return TEXT("Voice.Status.TurnedOff");
	case EBharatVoiceStatus::NoMicrophone: return TEXT("Voice.Status.NoMicrophone");
	case EBharatVoiceStatus::NotConnected: return TEXT("Voice.Status.NotConnected");
	default: return TEXT("Voice.Status.NeedsAgeCheck");
	}
}

bool UBharatVoiceSubsystem::HasMicrophonePermission() const
{
#if PLATFORM_ANDROID
	return UAndroidPermissionFunctionLibrary::CheckPermission(RecordAudioPermission);
#else
	return true;
#endif
}

void UBharatVoiceSubsystem::SetRoomAccess(const FBharatVoiceRoomAccess& Access)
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
#if PLATFORM_ANDROID
	// The microphone is asked for only when an eligible player actually has a room to talk in.
	if (!HasMicrophonePermission())
	{
		UAndroidPermissionFunctionLibrary::AcquirePermissions({RecordAudioPermission});
	}
#endif
	Provider->Join(Access);
}

void UBharatVoiceSubsystem::SetMode(EBharatVoiceMode Mode)
{
	LocalMode = Mode;
	const UWorld* World = GetGameInstance()->GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (UBharatVoiceStateComponent* State = Controller ? UBharatVoiceStateComponent::Get(Controller->PlayerState) : nullptr)
	{
		State->ServerSetMode(Mode);
	}
}

void UBharatVoiceSubsystem::CycleMode()
{
	SetMode(static_cast<EBharatVoiceMode>((static_cast<int32>(LocalMode) + 1) % 3));
}

void UBharatVoiceSubsystem::SetEnabled(bool bInEnabled)
{
	bEnabled = bInEnabled;
	Persist();
}

void UBharatVoiceSubsystem::SetPushToTalk(bool bInPushToTalk)
{
	bPushToTalk = bInPushToTalk;
	Persist();
}

void UBharatVoiceSubsystem::SetVolume(float InVolume)
{
	Volume = FMath::Clamp(InVolume, 0.f, 1.f);
	Persist();
}

void UBharatVoiceSubsystem::Persist() const
{
	UBharatVoiceSave* Data = Cast<UBharatVoiceSave>(UGameplayStatics::CreateSaveGameObject(UBharatVoiceSave::StaticClass()));
	Data->bEnabled = bEnabled;
	Data->bPushToTalk = bPushToTalk;
	Data->Volume = Volume;
	UGameplayStatics::SaveGameToSlot(Data, VoiceSlot, 0);
}

bool UBharatVoiceSubsystem::Tick(float DeltaSeconds)
{
	const UWorld* World = GetGameInstance()->GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const ABharatPlayerState* Mine = Controller ? Controller->GetPlayerState<ABharatPlayerState>() : nullptr;
	const bool bAdult = Mine && Mine->GetProfile().bVoiceEligible;

	using bharat::rules::EVoiceAvailability;
	const EVoiceAvailability Availability = bharat::rules::LocalVoiceAvailability(bAdult, bEnabled, !bAdult || HasMicrophonePermission());
	EBharatVoiceStatus NewStatus = EBharatVoiceStatus::NoMicrophone;
	if (Availability == EVoiceAvailability::Available)
	{
		NewStatus = Provider->IsConnected() ? EBharatVoiceStatus::Available : EBharatVoiceStatus::NotConnected;
	}
	else if (Availability == EVoiceAvailability::NotVerifiedAdult)
	{
		NewStatus = EBharatVoiceStatus::NeedsAgeCheck;
	}
	else if (Availability == EVoiceAvailability::DisabledInSettings)
	{
		NewStatus = EBharatVoiceStatus::TurnedOff;
	}
	if (NewStatus != Status)
	{
		Status = NewStatus;
		OnStatusChanged.Broadcast(Status);
	}

	const bharat::rules::FTransmitDecision Transmit = bharat::rules::DecideTransmit(Availability, bPushToTalk, bTalkHeld,
		Provider->IsLocalMicActive(), Mine && Mine->GetProfile().bVoiceShadowMuted);
	bShowTalking = Transmit.bShowTalking && Status == EBharatVoiceStatus::Available;
	Provider->SetTransmitting(Transmit.bSendAudio);

	AudibleSpeakers.Reset();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	const UBharatSafetySubsystem* Safety = GetGameInstance()->GetSubsystem<UBharatSafetySubsystem>();
	const APawn* MyPawn = Controller ? Controller->GetPawn() : nullptr;
	if (GameState && Mine && MyPawn)
	{
		TArray<TPair<double, FString>> Heard;
		for (const APlayerState* Other : GameState->PlayerArray)
		{
			const ABharatPlayerState* Peer = Cast<ABharatPlayerState>(Other);
			const UBharatVoiceStateComponent* Voice = UBharatVoiceStateComponent::Get(Peer);
			if (!Voice || Peer == Mine || Voice->GetParticipantId().IsEmpty())
			{
				continue;
			}
			bharat::rules::FVoiceListener Listener;
			Listener.bVerifiedAdult = bAdult;
			Listener.bVoiceEnabled = bEnabled;
			Listener.bMutedSpeaker = Safety && Safety->IsVoiceMuted(Peer->GetNakamaUserId());
			Listener.bBlocked = Safety && Safety->IsBlocked(Peer->GetNakamaUserId());
			Listener.VoiceVolume = Volume;
			bharat::rules::FVoicePeer Speaker;
			// The server publishes a participant id only for voice-eligible adults.
			Speaker.bVerifiedAdult = true;
			Speaker.Mode = static_cast<bharat::rules::EVoiceMode>(Voice->GetMode());
			const APawn* PeerPawn = Peer->GetPawn();
			const double Distance = PeerPawn ? FVector::Dist(MyPawn->GetActorLocation(), PeerPawn->GetActorLocation()) * 0.01 : 1e6;
			const double Gain = bharat::rules::ListenerGain(Listener, Speaker, Distance);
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
	if (UBharatSocialComponent* Social = UBharatSocialComponent::GetLocal(World))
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

void UBharatVoiceSubsystem::ApplyDuck(float DeltaSeconds)
{
	const double Target = bharat::rules::TargetDuckVolume(AudibleSpeakers.Num() > 0);
	const double Next = bharat::rules::StepDuckVolume(DuckVolume, Target, DeltaSeconds);
	const bool bActive = Next < 0.999;
	if (FMath::IsNearlyEqual(Next, DuckVolume, 0.001) && bActive == bDuckApplied)
	{
		return;
	}
	DuckVolume = Next;
	const UBharatVoiceSettings* Settings = GetDefault<UBharatVoiceSettings>();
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

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatVoiceStatusCommand(TEXT("Bharat.Social.Voice"), TEXT("Bharat.Social.Voice - prints the voice status and why"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>&, UWorld* World)
	{
		const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		if (const UBharatVoiceSubsystem* Voice = GameInstance ? GameInstance->GetSubsystem<UBharatVoiceSubsystem>() : nullptr)
		{
			UE_LOG(LogBharatSocial, Display, TEXT("Voice: %s, %d audible"), *UBharatVoiceSubsystem::GetStatusKey(Voice->GetStatus()).ToString(), Voice->GetAudibleSpeakers().Num());
		}
	}));
#endif
