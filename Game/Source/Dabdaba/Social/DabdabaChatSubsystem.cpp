// Copyright DABDABA. All rights reserved.

#include "Social/DabdabaChatSubsystem.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Net/DabdabaPlayerState.h"
#include "Social/DabdabaSafetySubsystem.h"
#include "Social/DabdabaSocialComponent.h"
#include "World/DabdabaZoneSubsystem.h"

namespace
{
	const dabdaba::rules::FChatFilter& SharedChatFilter()
	{
		static const dabdaba::rules::FChatFilter Filter = []()
		{
			dabdaba::rules::FChatFilter Built;
			Built.AddDefaultTerms();
			return Built;
		}();
		return Filter;
	}

	FString ChatZoneId(EDabdabaZone Zone)
	{
		return StaticEnum<EDabdabaZone>()->GetNameStringByValue(static_cast<int64>(Zone));
	}

	int64 ChatNowMs()
	{
		return FDateTime::UtcNow().ToUnixTimestamp() * 1000 + FDateTime::UtcNow().GetMillisecond();
	}
}

bool UDabdabaChatSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UDabdabaChatSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UDabdabaBackendSubsystem* Backend = Collection.InitializeDependency<UDabdabaBackendSubsystem>())
	{
		Backend->OnChatMessage.AddUniqueDynamic(this, &UDabdabaChatSubsystem::HandleMessage);
		Backend->OnChannelJoined.AddUniqueDynamic(this, &UDabdabaChatSubsystem::HandleJoined);
		Backend->OnSessionChanged.AddUniqueDynamic(this, &UDabdabaChatSubsystem::HandleSession);
	}
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UDabdabaChatSubsystem::Tick), 1.f);
}

void UDabdabaChatSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	Super::Deinitialize();
}

UDabdabaBackendSubsystem* UDabdabaChatSubsystem::GetBackend() const
{
	return GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
}

void UDabdabaChatSubsystem::HandleSession(bool bSignedIn)
{
	if (!bSignedIn)
	{
		Rooms.Reset();
		DirectChannels.Reset();
		PendingDirectText.Reset();
		Lines.Reset();
	}
}

bool UDabdabaChatSubsystem::Tick(float)
{
	const UDabdabaBackendSubsystem* Backend = GetBackend();
	const UDabdabaSocialComponent* Social = UDabdabaSocialComponent::GetLocal(GetGameInstance());
	if (!Backend || !Backend->IsSignedIn() || !Social || Social->GetCityId().IsEmpty())
	{
		return true;
	}
	const std::string City = TCHAR_TO_UTF8(*Social->GetCityId());
	SetRoom(EDabdabaChatKind::City, UTF8_TO_TCHAR(dabdaba::rules::CityRoomName(City).c_str()));

	const UWorld* World = GetGameInstance()->GetWorld();
	const UDabdabaZoneSubsystem* Zones = World ? World->GetSubsystem<UDabdabaZoneSubsystem>() : nullptr;
	if (Zones)
	{
		const EDabdabaZone Zone = Zones->GetLocalZone();
		SetRoom(EDabdabaChatKind::Zone, Zone == EDabdabaZone::None ? FString()
			: FString(UTF8_TO_TCHAR(dabdaba::rules::ZoneRoomName(City, TCHAR_TO_UTF8(*ChatZoneId(Zone))).c_str())));
	}
	SetRoom(EDabdabaChatKind::FactionRadio, Social->GetFactionRoom());
	SetRoom(EDabdabaChatKind::PublicRadio, Social->HasRadio() && RadioDeciMHz > 0
		? FString(UTF8_TO_TCHAR(dabdaba::rules::PublicRadioRoomName(City, RadioDeciMHz).c_str())) : FString());
	SetRoom(EDabdabaChatKind::Crew, CrewGroup);
	return true;
}

void UDabdabaChatSubsystem::SetRoom(EDabdabaChatKind Kind, const FString& Target)
{
	FRoom& Room = Rooms.FindOrAdd(Kind);
	if (Room.Target == Target)
	{
		return;
	}
	UDabdabaBackendSubsystem* Backend = GetBackend();
	if (!Room.ChannelId.IsEmpty())
	{
		Backend->LeaveChatChannel(Room.ChannelId);
	}
	Room.Target = Target;
	Room.ChannelId.Reset();
	if (!Target.IsEmpty())
	{
		// Radio is live only; the other channels keep history on Nakama.
		const bool bPersist = Kind != EDabdabaChatKind::FactionRadio && Kind != EDabdabaChatKind::PublicRadio;
		Backend->JoinChatChannel(Target, Kind == EDabdabaChatKind::Crew ? EDabdabaChatChannelType::Group : EDabdabaChatChannelType::Room, bPersist);
	}
}

void UDabdabaChatSubsystem::HandleJoined(bool bOk, const FString& Target, const FString& ChannelIdOrReason)
{
	if (!bOk)
	{
		UE_LOG(LogDabdabaSocial, Warning, TEXT("Chat channel refused: %s"), *ChannelIdOrReason);
		return;
	}
	for (TPair<EDabdabaChatKind, FRoom>& Pair : Rooms)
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

void UDabdabaChatSubsystem::HandleMessage(const FDabdabaChatMessage& Message)
{
	const UDabdabaSafetySubsystem* Safety = GetGameInstance()->GetSubsystem<UDabdabaSafetySubsystem>();
	if (Message.Text.IsEmpty() || (Safety && Safety->IsTextHidden(Message.SenderId)))
	{
		return;
	}
	FDabdabaChatLine Line;
	bool bKnown = false;
	for (const TPair<EDabdabaChatKind, FRoom>& Pair : Rooms)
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
		Line.Kind = EDabdabaChatKind::Direct;
	}
	if (!FilterText(Message.Text, bMaskProfanity, Line.Text))
	{
		return;
	}
	if (Lines.ContainsByPredicate([&Message](const FDabdabaChatLine& Item) { return Item.MessageId == Message.MessageId; }))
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
	UDabdabaSocialComponent* Social = UDabdabaSocialComponent::GetLocal(GetGameInstance());
	if (Social && !Line.bMine && FDateTime::UtcNow().ToUnixTimestamp() - Line.CreatedAtUnix < 15)
	{
		Social->NoteHeard(Line.SenderId);
	}
	OnLine.Broadcast(Line);
}

EDabdabaChatSendResult UDabdabaChatSubsystem::Precheck(const FString& Text) const
{
	const UWorld* World = GetGameInstance()->GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const ADabdabaPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	const bool bMuted = PlayerState && PlayerState->GetProfile().bTextMuted;
	switch (Limiter.CanSend(ChatNowMs(), TCHAR_TO_UTF8(*Text), bMuted))
	{
	case dabdaba::rules::EChatSendVerdict::Empty: return EDabdabaChatSendResult::Empty;
	case dabdaba::rules::EChatSendVerdict::TooLong: return EDabdabaChatSendResult::TooLong;
	case dabdaba::rules::EChatSendVerdict::RateLimited: return EDabdabaChatSendResult::TooFast;
	case dabdaba::rules::EChatSendVerdict::Repeated: return EDabdabaChatSendResult::Repeated;
	case dabdaba::rules::EChatSendVerdict::Muted: return EDabdabaChatSendResult::Muted;
	default: break;
	}
	FString Unused;
	return FilterText(Text, false, Unused) ? EDabdabaChatSendResult::Sent : EDabdabaChatSendResult::Blocked;
}

EDabdabaChatSendResult UDabdabaChatSubsystem::SendTo(const FString& ChannelId, const FString& Text)
{
	const EDabdabaChatSendResult Check = Precheck(Text);
	if (Check != EDabdabaChatSendResult::Sent)
	{
		return Check;
	}
	if (ChannelId.IsEmpty() || !GetBackend()->SendChatMessage(ChannelId, Text))
	{
		return EDabdabaChatSendResult::NotConnected;
	}
	Limiter.RecordSend(ChatNowMs(), TCHAR_TO_UTF8(*Text));
	if (UDabdabaSocialComponent* Social = UDabdabaSocialComponent::GetLocal(GetGameInstance()))
	{
		Social->NoteSpoke();
	}
	return EDabdabaChatSendResult::Sent;
}

bool UDabdabaChatSubsystem::CanUse(EDabdabaChatKind Kind) const
{
	const UDabdabaSocialComponent* Social = UDabdabaSocialComponent::GetLocal(GetGameInstance());
	switch (Kind)
	{
	case EDabdabaChatKind::FactionRadio: return Social && !Social->GetFactionRoom().IsEmpty();
	case EDabdabaChatKind::PublicRadio: return Social && Social->HasRadio();
	case EDabdabaChatKind::Crew: return !CrewGroup.IsEmpty();
	default: return true;
	}
}

EDabdabaChatSendResult UDabdabaChatSubsystem::Send(EDabdabaChatKind Kind, const FString& Text)
{
	if (!CanUse(Kind) || Kind == EDabdabaChatKind::Direct)
	{
		return EDabdabaChatSendResult::NoAccess;
	}
	const FRoom* Room = Rooms.Find(Kind);
	return SendTo(Room ? Room->ChannelId : FString(), Text);
}

void UDabdabaChatSubsystem::OpenDirect(const FString& PeerUserId)
{
	if (!PeerUserId.IsEmpty() && !DirectChannels.Contains(PeerUserId))
	{
		GetBackend()->JoinChatChannel(PeerUserId, EDabdabaChatChannelType::DirectMessage, true);
	}
}

EDabdabaChatSendResult UDabdabaChatSubsystem::SendDirect(const FString& PeerUserId, const FString& Text)
{
	if (const FString* ChannelId = DirectChannels.Find(PeerUserId))
	{
		return SendTo(*ChannelId, Text);
	}
	const EDabdabaChatSendResult Check = Precheck(Text);
	if (Check == EDabdabaChatSendResult::Sent)
	{
		PendingDirectText.Add(PeerUserId, Text);
		OpenDirect(PeerUserId);
	}
	return Check;
}

void UDabdabaChatSubsystem::SetCrewGroup(const FString& GroupId)
{
	CrewGroup = GroupId;
}

bool UDabdabaChatSubsystem::SetRadioFrequency(float FrequencyMHz)
{
	if (FrequencyMHz <= 0.f)
	{
		RadioDeciMHz = 0;
		return true;
	}
	const int32 DeciMHz = dabdaba::rules::RadioFrequencyToDeciMHz(FrequencyMHz);
	if (!CanUse(EDabdabaChatKind::PublicRadio) || !dabdaba::rules::IsValidRadioDeciMHz(DeciMHz))
	{
		return false;
	}
	RadioDeciMHz = DeciMHz;
	return true;
}

FString UDabdabaChatSubsystem::GetRadioFrequencyText() const
{
	return RadioDeciMHz > 0 ? FString(UTF8_TO_TCHAR(dabdaba::rules::FormatRadioFrequency(RadioDeciMHz).c_str())) : FString();
}

TArray<FDabdabaChatLine> UDabdabaChatSubsystem::GetLines(EDabdabaChatKind Kind, const FString& PeerUserId) const
{
	return Lines.FilterByPredicate([Kind, &PeerUserId](const FDabdabaChatLine& Line)
	{
		return Line.Kind == Kind && (Kind != EDabdabaChatKind::Direct || PeerUserId.IsEmpty() || Line.PeerId == PeerUserId);
	});
}

TArray<FString> UDabdabaChatSubsystem::BuildReportExcerpt(const FString& TargetUserId, int32 MaxExcerptLines) const
{
	TArray<FString> Out;
	for (int32 Index = Lines.Num() - 1; Index >= 0 && Out.Num() < MaxExcerptLines; --Index)
	{
		const FDabdabaChatLine& Line = Lines[Index];
		if (Line.SenderId == TargetUserId || Line.bMine)
		{
			Out.Insert(FString::Printf(TEXT("%s %s: %s"), *FDateTime::FromUnixTimestamp(Line.CreatedAtUnix).ToString(TEXT("%H:%M:%S")), *Line.SenderName, *Line.Text), 0);
		}
	}
	return Out;
}

TArray<FName> UDabdabaChatSubsystem::GetQuickPhraseKeys()
{
	return {TEXT("Chat.Quick.Namaste"), TEXT("Chat.Quick.Yes"), TEXT("Chat.Quick.No"), TEXT("Chat.Quick.Thanks"), TEXT("Chat.Quick.Wait"),
		TEXT("Chat.Quick.Help"), TEXT("Chat.Quick.Follow"), TEXT("Chat.Quick.Ride"), TEXT("Chat.Quick.Sorry"), TEXT("Chat.Quick.Bye")};
}

bool UDabdabaChatSubsystem::FilterText(const FString& Text, bool bMask, FString& OutText)
{
	const dabdaba::rules::FChatFilterResult Result = SharedChatFilter().Check(TCHAR_TO_UTF8(*Text), bMask);
	OutText = UTF8_TO_TCHAR(Result.Text.c_str());
	return !Result.bBlocked;
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaChatFilterCommand(TEXT("Dabdaba.Social.FilterChat"), TEXT("Dabdaba.Social.FilterChat <text> - runs the chat filter"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& Args, UWorld*)
	{
		FString Out;
		const bool bOk = UDabdabaChatSubsystem::FilterText(FString::Join(Args, TEXT(" ")), true, Out);
		UE_LOG(LogDabdabaSocial, Display, TEXT("%s: %s"), bOk ? TEXT("allowed") : TEXT("blocked"), *Out);
	}));
#endif
