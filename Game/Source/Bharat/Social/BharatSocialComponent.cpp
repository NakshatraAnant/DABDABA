// Copyright [Working title]. All rights reserved.

#include "Social/BharatSocialComponent.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatServerBackendSubsystem.h"
#include "Character/BharatCharacter.h"
#include "Core/BharatComponentInjection.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Law/BharatFactionComponent.h"
#include "Law/BharatWantedComponent.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Rules/ChatChannels.h"
#include "Social/BharatReplayClipSubsystem.h"
#include "Social/BharatSocialTypes.h"
#include "TimerManager.h"

BHARAT_INJECT_COMPONENT(ABharatPlayerController, UBharatSocialComponent, EBharatInjectWhere::Server);

namespace
{
	const TCHAR* RadioItemId = TEXT("gear_radio");

	UBharatServerBackendSubsystem* SocialServerBackend(const UActorComponent* Component)
	{
		const UWorld* World = Component->GetWorld();
		return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;
	}
}

UBharatSocialComponent::UBharatSocialComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UBharatSocialComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UBharatSocialComponent, CityId, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBharatSocialComponent, FactionRoom, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBharatSocialComponent, bHasRadio, COND_OwnerOnly);
}

void UBharatSocialComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		RefreshAccess();
		GetWorld()->GetTimerManager().SetTimer(AccessTimer, this, &UBharatSocialComponent::RefreshAccess, 5.f, true);
		GetWorld()->GetTimerManager().SetTimer(RadioTimer, this, &UBharatSocialComponent::RefreshRadioItem, 60.f, true, 5.f);
	}
}

void UBharatSocialComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AccessTimer);
		World->GetTimerManager().ClearTimer(RadioTimer);
	}
	Super::EndPlay(Reason);
}

UBharatSocialComponent* UBharatSocialComponent::GetLocal(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	return Controller ? Controller->FindComponentByClass<UBharatSocialComponent>() : nullptr;
}

void UBharatSocialComponent::RefreshAccess()
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const ABharatPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ABharatPlayerState>() : nullptr;
	if (!PlayerState)
	{
		return;
	}
	const UBharatServerBackendSubsystem* Backend = SocialServerBackend(this);
	const FString NewCity = Backend && !Backend->GetServerId().IsEmpty() ? Backend->GetServerId() : TEXT("local");

	FString NewRoom;
	const FString RadioKey = FPlatformMisc::GetEnvironmentVariable(TEXT("BHARAT_FACTION_RADIO_KEY"));
	const EBharatFaction Faction = PlayerState->GetProfile().Faction;
	if (Faction != EBharatFaction::None)
	{
		if (RadioKey.Len() >= 16)
		{
			NewRoom = UTF8_TO_TCHAR(bharat::rules::FactionRadioRoomName(TCHAR_TO_UTF8(*UBharatFactionComponent::FactionId(Faction)),
				TCHAR_TO_UTF8(*NewCity), TCHAR_TO_UTF8(*RadioKey)).c_str());
		}
		else
		{
			static bool bWarned = false;
			UE_CLOG(!bWarned, LogBharatSocial, Warning, TEXT("BHARAT_FACTION_RADIO_KEY is unset or under 16 characters; faction radio stays off"));
			bWarned = true;
		}
	}
	if (NewCity != CityId || NewRoom != FactionRoom)
	{
		CityId = NewCity;
		FactionRoom = NewRoom;
		OnAccessChanged.Broadcast();
	}
}

void UBharatSocialComponent::RefreshRadioItem()
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const ABharatPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ABharatPlayerState>() : nullptr;
	UBharatServerBackendSubsystem* Backend = SocialServerBackend(this);
	if (!PlayerState || PlayerState->GetCharacterId().IsEmpty() || !Backend || !Backend->IsConfigured())
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), PlayerState->GetCharacterId());
	Backend->CallServerRpc(TEXT("srv_inventory_list"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		if (!Result.bOk || !Result.Payload.IsValid())
		{
			return;
		}
		bool bFound = false;
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (Result.Payload->TryGetArrayField(TEXT("items"), Items))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Items)
			{
				const TSharedPtr<FJsonObject>* Item = nullptr;
				bFound |= Value.IsValid() && Value->TryGetObject(Item) && BharatBackendJson::GetString(**Item, TEXT("item_id")) == RadioItemId
					&& BharatBackendJson::GetInt64(**Item, TEXT("quantity")) > 0;
			}
		}
		if (bFound != bHasRadio)
		{
			bHasRadio = bFound;
			OnAccessChanged.Broadcast();
		}
	}));
}

bool UBharatSocialComponent::IsRealExchange(double SpokeAt, double HeardAt, double DistanceCm)
{
	return SpokeAt >= 0.0 && HeardAt >= 0.0 && FMath::Abs(SpokeAt - HeardAt) <= ExchangeWindowSeconds && DistanceCm <= ExchangeDistanceCm;
}

void UBharatSocialComponent::NoteSpoke()
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Now - LastSpokeSent >= TalkReportSeconds)
	{
		LastSpokeSent = Now;
		ServerNoteSpoke();
	}
}

void UBharatSocialComponent::NoteHeard(const FString& UserId)
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	double& Last = LastHeardSent.FindOrAdd(UserId, -1000.0);
	if (!UserId.IsEmpty() && Now - Last >= TalkReportSeconds)
	{
		Last = Now;
		ServerNoteHeard(UserId);
	}
}

void UBharatSocialComponent::ServerNoteSpoke_Implementation()
{
	SpokeSeconds = GetWorld()->GetTimeSeconds();
	// The listener's half may have arrived first.
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const ABharatPlayerState* Mine = Controller ? Controller->GetPlayerState<ABharatPlayerState>() : nullptr;
	const AGameStateBase* Game = GetWorld()->GetGameState();
	if (!Mine || !Game)
	{
		return;
	}
	for (const APlayerState* Each : Game->PlayerArray)
	{
		const APlayerController* Other = Each ? Each->GetPlayerController() : nullptr;
		UBharatSocialComponent* Listener = Other && Other != Controller ? Other->FindComponentByClass<UBharatSocialComponent>() : nullptr;
		if (const double* Heard = Listener ? Listener->HeardFrom.Find(Mine->GetNakamaUserId()) : nullptr)
		{
			Listener->MatchExchange(this, *Heard);
		}
	}
}

bool UBharatSocialComponent::ServerNoteHeard_Validate(const FString& UserId)
{
	return UserId.Len() <= 64;
}

void UBharatSocialComponent::ServerNoteHeard_Implementation(const FString& UserId)
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (auto It = HeardFrom.CreateIterator(); It; ++It)
	{
		if (Now - It.Value() > ExchangeWindowSeconds)
		{
			It.RemoveCurrent();
		}
	}
	const AGameStateBase* Game = GetWorld()->GetGameState();
	if (!Game)
	{
		return;
	}
	for (const APlayerState* Each : Game->PlayerArray)
	{
		const ABharatPlayerState* State = Cast<ABharatPlayerState>(Each);
		const APlayerController* Controller = State && State->GetNakamaUserId() == UserId ? State->GetPlayerController() : nullptr;
		if (Controller && Controller != GetOwner())
		{
			HeardFrom.Add(UserId, Now);
			MatchExchange(Controller->FindComponentByClass<UBharatSocialComponent>(), Now);
			return;
		}
	}
}

void UBharatSocialComponent::MatchExchange(UBharatSocialComponent* Speaker, double HeardSeconds)
{
	const APlayerController* Mine = Cast<APlayerController>(GetOwner());
	const APlayerController* Theirs = Speaker ? Cast<APlayerController>(Speaker->GetOwner()) : nullptr;
	const ABharatPlayerController* MyController = Cast<ABharatPlayerController>(Mine);
	const ABharatPlayerController* TheirController = Cast<ABharatPlayerController>(Theirs);
	// The characters, not the possessed pawns: a driver possesses the vehicle.
	AActor* Listener = MyController ? Cast<AActor>(MyController->GetBharatCharacter()) : nullptr;
	AActor* Talker = TheirController ? Cast<AActor>(TheirController->GetBharatCharacter()) : nullptr;
	if (Listener && Talker && IsRealExchange(Speaker->SpokeSeconds, HeardSeconds, FVector::Dist(Listener->GetActorLocation(), Talker->GetActorLocation())))
	{
		if (UBharatWantedComponent* Wanted = UBharatWantedComponent::Get(Listener))
		{
			Wanted->NoteInteraction(Talker);
		}
	}
}

void UBharatSocialComponent::OnRep_Access()
{
	OnAccessChanged.Broadcast();
}

void UBharatSocialComponent::CaptureClip(const FString& TargetUserId, FBharatClipReady OnReady)
{
	PendingClip = OnReady;
	ServerCaptureClip(TargetUserId);
}

bool UBharatSocialComponent::ServerCaptureClip_Validate(const FString& TargetUserId)
{
	return TargetUserId.Len() <= 64;
}

void UBharatSocialComponent::ServerCaptureClip_Implementation(const FString& TargetUserId)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const ABharatPlayerState* Reporter = Controller ? Controller->GetPlayerState<ABharatPlayerState>() : nullptr;
	UBharatReplayClipSubsystem* Clips = GetWorld()->GetSubsystem<UBharatReplayClipSubsystem>();
	if (!Reporter || !Clips || Now - LastClipSeconds < ClipCooldownSeconds)
	{
		ClientClipReady(FString(), TEXT("clip_unavailable"));
		return;
	}
	LastClipSeconds = Now;
	const FString ClipId = Clips->CaptureClip(Reporter->GetNakamaUserId(), TargetUserId);
	if (!ClipId.IsEmpty())
	{
		OpenClips.Add(ClipId);
	}
	ClientClipReady(ClipId, ClipId.IsEmpty() ? TEXT("clip_unavailable") : FString());
}

void UBharatSocialComponent::ClientClipReady_Implementation(const FString& ClipId, const FString& Reason)
{
	const FBharatClipReady Callback = PendingClip;
	PendingClip.Unbind();
	Callback.ExecuteIfBound(ClipId, Reason);
}

void UBharatSocialComponent::AttachClip(const FString& ReportId, const FString& ClipId, const TArray<FString>& ChatLog)
{
	TArray<FString> Trimmed;
	for (int32 Index = FMath::Max(0, ChatLog.Num() - MaxChatLogLines); Index < ChatLog.Num(); ++Index)
	{
		Trimmed.Add(ChatLog[Index].Left(300));
	}
	ServerAttachClip(ReportId, ClipId, Trimmed);
}

bool UBharatSocialComponent::ServerAttachClip_Validate(const FString& ReportId, const FString& ClipId, const TArray<FString>& ChatLog)
{
	return ReportId.Len() <= 64 && ClipId.Len() <= 64 && ChatLog.Num() <= MaxChatLogLines;
}

void UBharatSocialComponent::ServerAttachClip_Implementation(const FString& ReportId, const FString& ClipId, const TArray<FString>& ChatLog)
{
	// The clip id must be one this player captured; it is spent here so one clip cannot be written twice.
	if (ReportId.IsEmpty() || OpenClips.Remove(ClipId) == 0)
	{
		return;
	}
	if (UBharatReplayClipSubsystem* Clips = GetWorld()->GetSubsystem<UBharatReplayClipSubsystem>())
	{
		Clips->WriteAndAttach(ClipId, ReportId, ChatLog);
	}
}
