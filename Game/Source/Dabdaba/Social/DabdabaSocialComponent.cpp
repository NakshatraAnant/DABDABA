// Copyright DABDABA. All rights reserved.

#include "Social/DabdabaSocialComponent.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaServerBackendSubsystem.h"
#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaComponentInjection.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Law/DabdabaFactionComponent.h"
#include "Law/DabdabaWantedComponent.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Rules/ChatChannels.h"
#include "Social/DabdabaReplayClipSubsystem.h"
#include "Social/DabdabaSocialTypes.h"
#include "TimerManager.h"

DABDABA_INJECT_COMPONENT(ADabdabaPlayerController, UDabdabaSocialComponent, EDabdabaInjectWhere::Server);

namespace
{
	const TCHAR* RadioItemId = TEXT("gear_radio");

	UDabdabaServerBackendSubsystem* SocialServerBackend(const UActorComponent* Component)
	{
		const UWorld* World = Component->GetWorld();
		return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;
	}
}

UDabdabaSocialComponent::UDabdabaSocialComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDabdabaSocialComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UDabdabaSocialComponent, CityId, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDabdabaSocialComponent, FactionRoom, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDabdabaSocialComponent, bHasRadio, COND_OwnerOnly);
}

void UDabdabaSocialComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		RefreshAccess();
		GetWorld()->GetTimerManager().SetTimer(AccessTimer, this, &UDabdabaSocialComponent::RefreshAccess, 5.f, true);
		GetWorld()->GetTimerManager().SetTimer(RadioTimer, this, &UDabdabaSocialComponent::RefreshRadioItem, 60.f, true, 5.f);
	}
}

void UDabdabaSocialComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AccessTimer);
		World->GetTimerManager().ClearTimer(RadioTimer);
	}
	Super::EndPlay(Reason);
}

UDabdabaSocialComponent* UDabdabaSocialComponent::GetLocal(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	return Controller ? Controller->FindComponentByClass<UDabdabaSocialComponent>() : nullptr;
}

void UDabdabaSocialComponent::RefreshAccess()
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const ADabdabaPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	if (!PlayerState)
	{
		return;
	}
	const UDabdabaServerBackendSubsystem* Backend = SocialServerBackend(this);
	const FString NewCity = Backend && !Backend->GetServerId().IsEmpty() ? Backend->GetServerId() : TEXT("local");

	FString NewRoom;
	const FString RadioKey = FPlatformMisc::GetEnvironmentVariable(TEXT("DABDABA_FACTION_RADIO_KEY"));
	const EDabdabaFaction Faction = PlayerState->GetProfile().Faction;
	if (Faction != EDabdabaFaction::None)
	{
		if (RadioKey.Len() >= 16)
		{
			NewRoom = UTF8_TO_TCHAR(dabdaba::rules::FactionRadioRoomName(TCHAR_TO_UTF8(*UDabdabaFactionComponent::FactionId(Faction)),
				TCHAR_TO_UTF8(*NewCity), TCHAR_TO_UTF8(*RadioKey)).c_str());
		}
		else
		{
			static bool bWarned = false;
			UE_CLOG(!bWarned, LogDabdabaSocial, Warning, TEXT("DABDABA_FACTION_RADIO_KEY is unset or under 16 characters; faction radio stays off"));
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

void UDabdabaSocialComponent::RefreshRadioItem()
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const ADabdabaPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	UDabdabaServerBackendSubsystem* Backend = SocialServerBackend(this);
	if (!PlayerState || PlayerState->GetCharacterId().IsEmpty() || !Backend || !Backend->IsConfigured())
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), PlayerState->GetCharacterId());
	Backend->CallServerRpc(TEXT("srv_inventory_list"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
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
				bFound |= Value.IsValid() && Value->TryGetObject(Item) && DabdabaBackendJson::GetString(**Item, TEXT("item_id")) == RadioItemId
					&& DabdabaBackendJson::GetInt64(**Item, TEXT("quantity")) > 0;
			}
		}
		if (bFound != bHasRadio)
		{
			bHasRadio = bFound;
			OnAccessChanged.Broadcast();
		}
	}));
}

bool UDabdabaSocialComponent::IsRealExchange(double SpokeAt, double HeardAt, double DistanceCm)
{
	return SpokeAt >= 0.0 && HeardAt >= 0.0 && FMath::Abs(SpokeAt - HeardAt) <= ExchangeWindowSeconds && DistanceCm <= ExchangeDistanceCm;
}

void UDabdabaSocialComponent::NoteSpoke()
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Now - LastSpokeSent >= TalkReportSeconds)
	{
		LastSpokeSent = Now;
		ServerNoteSpoke();
	}
}

void UDabdabaSocialComponent::NoteHeard(const FString& UserId)
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	double& Last = LastHeardSent.FindOrAdd(UserId, -1000.0);
	if (!UserId.IsEmpty() && Now - Last >= TalkReportSeconds)
	{
		Last = Now;
		ServerNoteHeard(UserId);
	}
}

void UDabdabaSocialComponent::ServerNoteSpoke_Implementation()
{
	SpokeSeconds = GetWorld()->GetTimeSeconds();
	// The listener's half may have arrived first.
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const ADabdabaPlayerState* Mine = Controller ? Controller->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	const AGameStateBase* Game = GetWorld()->GetGameState();
	if (!Mine || !Game)
	{
		return;
	}
	for (const APlayerState* Each : Game->PlayerArray)
	{
		const APlayerController* Other = Each ? Each->GetPlayerController() : nullptr;
		UDabdabaSocialComponent* Listener = Other && Other != Controller ? Other->FindComponentByClass<UDabdabaSocialComponent>() : nullptr;
		if (const double* Heard = Listener ? Listener->HeardFrom.Find(Mine->GetNakamaUserId()) : nullptr)
		{
			Listener->MatchExchange(this, *Heard);
		}
	}
}

bool UDabdabaSocialComponent::ServerNoteHeard_Validate(const FString& UserId)
{
	return UserId.Len() <= 64;
}

void UDabdabaSocialComponent::ServerNoteHeard_Implementation(const FString& UserId)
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
		const ADabdabaPlayerState* State = Cast<ADabdabaPlayerState>(Each);
		const APlayerController* Controller = State && State->GetNakamaUserId() == UserId ? State->GetPlayerController() : nullptr;
		if (Controller && Controller != GetOwner())
		{
			HeardFrom.Add(UserId, Now);
			MatchExchange(Controller->FindComponentByClass<UDabdabaSocialComponent>(), Now);
			return;
		}
	}
}

void UDabdabaSocialComponent::MatchExchange(UDabdabaSocialComponent* Speaker, double HeardSeconds)
{
	const APlayerController* Mine = Cast<APlayerController>(GetOwner());
	const APlayerController* Theirs = Speaker ? Cast<APlayerController>(Speaker->GetOwner()) : nullptr;
	const ADabdabaPlayerController* MyController = Cast<ADabdabaPlayerController>(Mine);
	const ADabdabaPlayerController* TheirController = Cast<ADabdabaPlayerController>(Theirs);
	// The characters, not the possessed pawns: a driver possesses the vehicle.
	AActor* Listener = MyController ? Cast<AActor>(MyController->GetDabdabaCharacter()) : nullptr;
	AActor* Talker = TheirController ? Cast<AActor>(TheirController->GetDabdabaCharacter()) : nullptr;
	if (Listener && Talker && IsRealExchange(Speaker->SpokeSeconds, HeardSeconds, FVector::Dist(Listener->GetActorLocation(), Talker->GetActorLocation())))
	{
		if (UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(Listener))
		{
			Wanted->NoteInteraction(Talker);
		}
	}
}

void UDabdabaSocialComponent::OnRep_Access()
{
	OnAccessChanged.Broadcast();
}

void UDabdabaSocialComponent::CaptureClip(const FString& TargetUserId, FDabdabaClipReady OnReady)
{
	PendingClip = OnReady;
	ServerCaptureClip(TargetUserId);
}

bool UDabdabaSocialComponent::ServerCaptureClip_Validate(const FString& TargetUserId)
{
	return TargetUserId.Len() <= 64;
}

void UDabdabaSocialComponent::ServerCaptureClip_Implementation(const FString& TargetUserId)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	const ADabdabaPlayerState* Reporter = Controller ? Controller->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	UDabdabaReplayClipSubsystem* Clips = GetWorld()->GetSubsystem<UDabdabaReplayClipSubsystem>();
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

void UDabdabaSocialComponent::ClientClipReady_Implementation(const FString& ClipId, const FString& Reason)
{
	const FDabdabaClipReady Callback = PendingClip;
	PendingClip.Unbind();
	Callback.ExecuteIfBound(ClipId, Reason);
}

void UDabdabaSocialComponent::AttachClip(const FString& ReportId, const FString& ClipId, const TArray<FString>& ChatLog)
{
	TArray<FString> Trimmed;
	for (int32 Index = FMath::Max(0, ChatLog.Num() - MaxChatLogLines); Index < ChatLog.Num(); ++Index)
	{
		Trimmed.Add(ChatLog[Index].Left(300));
	}
	ServerAttachClip(ReportId, ClipId, Trimmed);
}

bool UDabdabaSocialComponent::ServerAttachClip_Validate(const FString& ReportId, const FString& ClipId, const TArray<FString>& ChatLog)
{
	return ReportId.Len() <= 64 && ClipId.Len() <= 64 && ChatLog.Num() <= MaxChatLogLines;
}

void UDabdabaSocialComponent::ServerAttachClip_Implementation(const FString& ReportId, const FString& ClipId, const TArray<FString>& ChatLog)
{
	// The clip id must be one this player captured; it is spent here so one clip cannot be written twice.
	if (ReportId.IsEmpty() || OpenClips.Remove(ClipId) == 0)
	{
		return;
	}
	if (UDabdabaReplayClipSubsystem* Clips = GetWorld()->GetSubsystem<UDabdabaReplayClipSubsystem>())
	{
		Clips->WriteAndAttach(ClipId, ReportId, ChatLog);
	}
}
