// Copyright [Working title]. All rights reserved.

#include "Social/BharatChatSubsystem.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Net/BharatPlayerState.h"
#include "Social/BharatSafetySubsystem.h"
#include "Social/BharatSocialComponent.h"
#include "World/BharatZoneSubsystem.h"

namespace
{
	const bharat::rules::FChatFilter& SharedChatFilter()
	{
		static const bharat::rules::FChatFilter Filter = []()
		{
			bharat::rules::FChatFilter Built;
			Built.AddDefaultTerms();
			return Built;
		}();
		return Filter;
	}

	FString ChatZoneId(EBharatZone Zone)
	{
		return StaticEnum<EBharatZone>()->GetNameStringByValue(static_cast<int64>(Zone));
	}

	int64 ChatNowMs()
	{
		return FDateTime::UtcNow().ToUnixTimestamp() * 1000 + FDateTime::UtcNow().GetMillisecond();
	}
}

bool UBharatChatSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UBharatChatSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UBharatBackendSubsystem* Backend = Collection.InitializeDependency<UBharatBackendSubsystem>())
	{
		Backend->OnChatMessage.AddUniqueDynamic(this, &UBharatChatSubsystem::HandleMessage);
		Backend->OnChannelJoined.AddUniqueDynamic(this, &UBharatChatSubsystem::HandleJoined);
		Backend->OnSessionChanged.AddUniqueDynamic(this, &UBharatChatSubsystem::HandleSession);
	}
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBharatChatSubsystem::Tick), 1.f);
}

void UBharatChatSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Super::Deinitialize();
}

UBharatBackendSubsystem* UBharatChatSubsystem::GetBackend() const
{
	return GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
}

void UBharatChatSubsystem::HandleSession(bool bSignedIn)
{
	if (!bSignedIn)
	{
		Rooms.Reset();
		DirectChannels.Reset();
		PendingDirectText.Reset();
		Lines.Reset();
	}
}

bool UBharatChatSubsystem::Tick(float)
{
	const UBharatBackendSubsystem* Backend = GetBackend();
	const UBharatSocialComponent* Social = UBharatSocialComponent::GetLocal(GetGameInstance());
	if (!Backend || !Backend->IsSignedIn() || !Social || Social->GetCityId().IsEmpty())
	{
		return true;
	}
	const std::string City = TCHAR_TO_UTF8(*Social->GetCityId());
	SetRoom(EBharatChatKind::City, UTF8_TO_TCHAR(bharat::rules::CityRoomName(City).c_str()));

	const UWorld* World = GetGameInstance()->GetWorld();
	const UBharatZoneSubsystem* Zones = World ? World->GetSubsystem<UBharatZoneSubsystem>() : nullptr;
	if (Zones)
	{
		const EBharatZone Zone = Zones->GetLocalZone();
		SetRoom(EBharatChatKind::Zone, Zone == EBharatZone::None ? FString()
			: FString(UTF8_TO_TCHAR(bharat::rules::ZoneRoomName(City, TCHAR_TO_UTF8(*ChatZoneId(Zone))).c_str())));
	}
	SetRoom(EBharatChatKind::FactionRadio, Social->GetFactionRoom());
	SetRoom(EBharatChatKind::PublicRadio, Social->HasRadio() && RadioDeciMHz > 0
		? FString(UTF8_TO_TCHAR(bharat::rules::PublicRadioRoomName(City, RadioDeciMHz).c_str())) : FString());
	SetRoom(EBharatChatKind::Crew, CrewGroup);
	return true;
}

void UBharatChatSubsystem::SetRoom(EBharatChatKind Kind, const FString& Target)
{
	FRoom& Room = Rooms.FindOrAdd(Kind);
	if (Room.Target == Target)
	{
		return;
	}
	UBharatBackendSubsystem* Backend = GetBackend();
	if (!Room.ChannelId.IsEmpty())
	{
		Backend->LeaveChatChannel(Room.ChannelId);
	}
	Room.Target = Target;
	Room.ChannelId.Reset();
	if (!Target.IsEmpty())
	{
		// Radio is live only; the other channels keep history on Nakama.
		const bool bPersist = Kind != EBharatChatKind::FactionRadio && Kind != EBharatChatKind::PublicRadio;
		Backend->JoinChatChannel(Target, Kind == EBharatChatKind::Crew ? EBharatChatChannelType::Group : EBharatChatChannelType::Room, bPersist);
	}
}

void UBharatChatSubsystem::HandleJoined(bool bOk, const FString& Target, const FString& ChannelIdOrReason)
{
	if (!bOk)
	{
		UE_LOG(LogBharatSocial, Warning, TEXT("Chat channel refused: %s"), *ChannelIdOrReason);
		return;
	}
	for (TPair<EBharatChatKind, FRoom>& Pair : Rooms)
	{
		if (Pair.Value.Target == Target)
		{
			Pair.Value.ChannelId = ChannelIdOrReason;
			return;
		}
	}
	// Not a room, so it is a direct channel and the target is the other player's user id.
	DirectChannels.Add(Target, ChannelIdOrReason);
	FString Waiting;
	if (PendingDirectText.RemoveAndCopyValue(Target, Waiting))
	{
		SendTo(ChannelIdOrReason, Waiting);
	}
}

void UBharatChatSubsystem::HandleMessage(const FBharatChatMessage& Message)
{
	const UBharatSafetySubsystem* Safety = GetGameInstance()->GetSubsystem<UBharatSafetySubsystem>();
	if (Message.Text.IsEmpty() || (Safety && Safety->IsTextHidden(Message.SenderId)))
	{
		return;
	}
	FBharatChatLine Line;
	bool bKnown = false;
	for (const TPair<EBharatChatKind, FRoom>& Pair : Rooms)
	{
		if (Pair.Value.ChannelId == Message.ChannelId)
		{
			Line.Kind = Pair.Key;
			bKnown = true;
		}
	}
	if (!bKnown)
	{
		if (const FString* Peer = DirectChannels.FindKey(Message.ChannelId))
		{
			Line.PeerId = *Peer;
		}
		else if (Message.ChannelId.StartsWith(TEXT("4.")))
		{
			// Nakama direct channel ids start with "4."; a message here opens the conversation.
			Line.PeerId = Message.SenderId;
			DirectChannels.Add(Message.SenderId, Message.ChannelId);
		}
		else
		{
			return;
		}
		Line.Kind = EBharatChatKind::Direct;
	}
	if (!FilterText(Message.Text, bMaskProfanity, Line.Text))
	{
		return;
	}
	if (Lines.ContainsByPredicate([&Message](const FBharatChatLine& Item) { return Item.MessageId == Message.MessageId; }))
	{
		return;
	}
	Line.MessageId = Message.MessageId;
	Line.SenderId = Message.SenderId;
	Line.SenderName = Message.SenderName;
	Line.CreatedAtUnix = Message.CreatedAtUnix;
	Line.bMine = GetBackend()->GetSession().UserId == Message.SenderId;
	Lines.Add(Line);
	if (Lines.Num() > MaxLines)
	{
		Lines.RemoveAt(0, Lines.Num() - MaxLines);
	}
	// Old lines load when a channel is joined; only fresh ones are part of a conversation.
	UBharatSocialComponent* Social = UBharatSocialComponent::GetLocal(GetGameInstance());
	if (Social && !Line.bMine && FDateTime::UtcNow().ToUnixTimestamp() - Line.CreatedAtUnix < 15)
	{
		Social->NoteHeard(Line.SenderId);
	}
	OnLine.Broadcast(Line);
}

EBharatChatSendResult UBharatChatSubsystem::Precheck(const FString& Text) const
{
	const UWorld* World = GetGameInstance()->GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const ABharatPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ABharatPlayerState>() : nullptr;
	const bool bMuted = PlayerState && PlayerState->GetProfile().bTextMuted;
	switch (Limiter.CanSend(ChatNowMs(), TCHAR_TO_UTF8(*Text), bMuted))
	{
	case bharat::rules::EChatSendVerdict::Empty: return EBharatChatSendResult::Empty;
	case bharat::rules::EChatSendVerdict::TooLong: return EBharatChatSendResult::TooLong;
	case bharat::rules::EChatSendVerdict::RateLimited: return EBharatChatSendResult::TooFast;
	case bharat::rules::EChatSendVerdict::Repeated: return EBharatChatSendResult::Repeated;
	case bharat::rules::EChatSendVerdict::Muted: return EBharatChatSendResult::Muted;
	default: break;
	}
	FString Unused;
	return FilterText(Text, false, Unused) ? EBharatChatSendResult::Sent : EBharatChatSendResult::Blocked;
}

EBharatChatSendResult UBharatChatSubsystem::SendTo(const FString& ChannelId, const FString& Text)
{
	const EBharatChatSendResult Check = Precheck(Text);
	if (Check != EBharatChatSendResult::Sent)
	{
		return Check;
	}
	if (ChannelId.IsEmpty() || !GetBackend()->SendChatMessage(ChannelId, Text))
	{
		return EBharatChatSendResult::NotConnected;
	}
	Limiter.RecordSend(ChatNowMs(), TCHAR_TO_UTF8(*Text));
	if (UBharatSocialComponent* Social = UBharatSocialComponent::GetLocal(GetGameInstance()))
	{
		Social->NoteSpoke();
	}
	return EBharatChatSendResult::Sent;
}

bool UBharatChatSubsystem::CanUse(EBharatChatKind Kind) const
{
	const UBharatSocialComponent* Social = UBharatSocialComponent::GetLocal(GetGameInstance());
	switch (Kind)
	{
	case EBharatChatKind::FactionRadio: return Social && !Social->GetFactionRoom().IsEmpty();
	case EBharatChatKind::PublicRadio: return Social && Social->HasRadio();
	case EBharatChatKind::Crew: return !CrewGroup.IsEmpty();
	default: return true;
	}
}

EBharatChatSendResult UBharatChatSubsystem::Send(EBharatChatKind Kind, const FString& Text)
{
	if (!CanUse(Kind) || Kind == EBharatChatKind::Direct)
	{
		return EBharatChatSendResult::NoAccess;
	}
	const FRoom* Room = Rooms.Find(Kind);
	return SendTo(Room ? Room->ChannelId : FString(), Text);
}

void UBharatChatSubsystem::OpenDirect(const FString& PeerUserId)
{
	if (!PeerUserId.IsEmpty() && !DirectChannels.Contains(PeerUserId))
	{
		GetBackend()->JoinChatChannel(PeerUserId, EBharatChatChannelType::DirectMessage, true);
	}
}

EBharatChatSendResult UBharatChatSubsystem::SendDirect(const FString& PeerUserId, const FString& Text)
{
	if (const FString* ChannelId = DirectChannels.Find(PeerUserId))
	{
		return SendTo(*ChannelId, Text);
	}
	const EBharatChatSendResult Check = Precheck(Text);
	if (Check == EBharatChatSendResult::Sent)
	{
		PendingDirectText.Add(PeerUserId, Text);
		OpenDirect(PeerUserId);
	}
	return Check;
}

void UBharatChatSubsystem::SetCrewGroup(const FString& GroupId)
{
	CrewGroup = GroupId;
}

bool UBharatChatSubsystem::SetRadioFrequency(float FrequencyMHz)
{
	if (FrequencyMHz <= 0.f)
	{
		RadioDeciMHz = 0;
		return true;
	}
	const int32 DeciMHz = bharat::rules::RadioFrequencyToDeciMHz(FrequencyMHz);
	if (!CanUse(EBharatChatKind::PublicRadio) || !bharat::rules::IsValidRadioDeciMHz(DeciMHz))
	{
		return false;
	}
	RadioDeciMHz = DeciMHz;
	return true;
}

FString UBharatChatSubsystem::GetRadioFrequencyText() const
{
	return RadioDeciMHz > 0 ? FString(UTF8_TO_TCHAR(bharat::rules::FormatRadioFrequency(RadioDeciMHz).c_str())) : FString();
}

TArray<FBharatChatLine> UBharatChatSubsystem::GetLines(EBharatChatKind Kind, const FString& PeerUserId) const
{
	return Lines.FilterByPredicate([Kind, &PeerUserId](const FBharatChatLine& Line)
	{
		return Line.Kind == Kind && (Kind != EBharatChatKind::Direct || PeerUserId.IsEmpty() || Line.PeerId == PeerUserId);
	});
}

TArray<FString> UBharatChatSubsystem::BuildReportExcerpt(const FString& TargetUserId, int32 MaxExcerptLines) const
{
	TArray<FString> Out;
	for (int32 Index = Lines.Num() - 1; Index >= 0 && Out.Num() < MaxExcerptLines; --Index)
	{
		const FBharatChatLine& Line = Lines[Index];
		if (Line.SenderId == TargetUserId || Line.bMine)
		{
			Out.Insert(FString::Printf(TEXT("%s %s: %s"), *FDateTime::FromUnixTimestamp(Line.CreatedAtUnix).ToString(TEXT("%H:%M:%S")), *Line.SenderName, *Line.Text), 0);
		}
	}
	return Out;
}

TArray<FName> UBharatChatSubsystem::GetQuickPhraseKeys()
{
	return {TEXT("Chat.Quick.Namaste"), TEXT("Chat.Quick.Yes"), TEXT("Chat.Quick.No"), TEXT("Chat.Quick.Thanks"), TEXT("Chat.Quick.Wait"),
		TEXT("Chat.Quick.Help"), TEXT("Chat.Quick.Follow"), TEXT("Chat.Quick.Ride"), TEXT("Chat.Quick.Sorry"), TEXT("Chat.Quick.Bye")};
}

bool UBharatChatSubsystem::FilterText(const FString& Text, bool bMask, FString& OutText)
{
	const bharat::rules::FChatFilterResult Result = SharedChatFilter().Check(TCHAR_TO_UTF8(*Text), bMask);
	OutText = UTF8_TO_TCHAR(Result.Text.c_str());
	return !Result.bBlocked;
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatChatFilterCommand(TEXT("Bharat.Social.FilterChat"), TEXT("Bharat.Social.FilterChat <text> - runs the chat filter"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& Args, UWorld*)
	{
		FString Out;
		const bool bOk = UBharatChatSubsystem::FilterText(FString::Join(Args, TEXT(" ")), true, Out);
		UE_LOG(LogBharatSocial, Display, TEXT("%s: %s"), bOk ? TEXT("allowed") : TEXT("blocked"), *Out);
	}));
#endif
