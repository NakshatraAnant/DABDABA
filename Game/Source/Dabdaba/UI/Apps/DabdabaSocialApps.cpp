// See DabdabaSocialApps.h.

#include "UI/Apps/DabdabaSocialApps.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Character/DabdabaCharacter.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "Social/DabdabaChatSubsystem.h"
#include "Social/DabdabaSafetySubsystem.h"
#include "UI/DabdabaClientSettings.h"
#include "UI/DabdabaHud.h"
#include "UI/DabdabaUIManager.h"
#include "UnrealClient.h"

namespace
{
	constexpr int32 ShownChatLines = 60;

	FText SendProblem(EDabdabaChatSendResult Result)
	{
		return DabdabaText::Get(TEXT("Chat.Error.") + StaticEnum<EDabdabaChatSendResult>()->GetNameStringByValue(static_cast<int64>(Result)));
	}

	FText TimeOf(int64 Unix)
	{
		// India has one time zone; players talk about evenings in the city, not UTC.
		const FDateTime Local = FDateTime::FromUnixTimestamp(Unix) + FTimespan(5, 30, 0);
		return FText::FromString(FString::Printf(TEXT("%02d:%02d"), Local.GetHour(), Local.GetMinute()));
	}
}

const TCHAR* UDabdabaMessagesApp::TabKey(EDabdabaChatKind InKind)
{
	switch (InKind)
	{
	case EDabdabaChatKind::City: return TEXT("Chat.Tab.City");
	case EDabdabaChatKind::Zone: return TEXT("Chat.Tab.Zone");
	case EDabdabaChatKind::Crew: return TEXT("Chat.Tab.Crew");
	case EDabdabaChatKind::FactionRadio: return TEXT("Chat.Tab.Faction");
	case EDabdabaChatKind::PublicRadio: return TEXT("Chat.Tab.Radio");
	default: return TEXT("Chat.Tab.Direct");
	}
}

void UDabdabaMessagesApp::OnShown()
{
	if (UDabdabaChatSubsystem* Chat = Sub<UDabdabaChatSubsystem>())
	{
		Chat->OnLine.AddUniqueDynamic(this, &UDabdabaMessagesApp::HandleLine);
		Frequency = Chat->GetRadioFrequencyText();
	}
	if (UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer()))
	{
		Phone->OnNotified.AddUniqueDynamic(this, &UDabdabaMessagesApp::HandleNotified);
	}
	if (!Argument.IsEmpty())
	{
		Kind = EDabdabaChatKind::Direct;
		Peer = Argument;
		bNotices = false;
		if (UDabdabaChatSubsystem* Chat = Sub<UDabdabaChatSubsystem>())
		{
			Chat->OpenDirect(Peer);
		}
	}
}

void UDabdabaMessagesApp::OnClosed()
{
	if (UDabdabaChatSubsystem* Chat = Sub<UDabdabaChatSubsystem>())
	{
		Chat->OnLine.RemoveAll(this);
	}
	if (UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer()))
	{
		Phone->OnNotified.RemoveAll(this);
	}
}

void UDabdabaMessagesApp::HandleLine(const FDabdabaChatLine&)
{
	Redraw();
}

void UDabdabaMessagesApp::HandleNotified(const FDabdabaPhoneNotificationEntry&)
{
	Redraw();
}

void UDabdabaMessagesApp::SendText(const FString& Text)
{
	UDabdabaChatSubsystem* Chat = Sub<UDabdabaChatSubsystem>();
	if (!Chat)
	{
		return;
	}
	const EDabdabaChatSendResult Result = Kind == EDabdabaChatKind::Direct ? Chat->SendDirect(Peer, Text) : Chat->Send(Kind, Text);
	if (Result == EDabdabaChatSendResult::Sent)
	{
		Draft.Reset();
		SetStatus(FText::GetEmpty(), false);
	}
	else
	{
		SetStatus(SendProblem(Result), true);
	}
	Redraw();
}

void UDabdabaMessagesApp::SendDraft()
{
	SendText(Draft);
}

UWidget* UDabdabaMessagesApp::BuildNotices(const FDabdabaUI& UI)
{
	const UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer());
	TArray<FDabdabaPhoneNotificationEntry> All = Phone ? Phone->GetHistory() : TArray<FDabdabaPhoneNotificationEntry>();
	All.Sort([](const FDabdabaPhoneNotificationEntry& A, const FDabdabaPhoneNotificationEntry& B) { return A.Id > B.Id; });
	TArray<FDabdabaItem> Rows;
	for (const FDabdabaPhoneNotificationEntry& Entry : All)
	{
		const int32 Id = Entry.Id;
		Rows.Add(UI.Tappable(UI.Column({ UI.Text(Entry.Notification.Title, 15.f, Entry.bRead ? EDabdabaUIColour::Muted : EDabdabaUIColour::Paper, true), UI.Para(Entry.Notification.Body) }, 2.f), [this, Id]()
		{
			if (UDabdabaPhoneComponent* Each = UDabdabaPhoneComponent::Get(GetOwningPlayer()))
			{
				Each->OpenNotification(Id);
			}
			Redraw();
		}));
	}
	return All.Num() > 0 ? static_cast<UWidget*>(UI.Column(Rows)) : UI.Para(DabdabaText::Get(TEXT("Chat.NoNotices")));
}

UWidget* UDabdabaMessagesApp::BuildApp(const FDabdabaUI& UI)
{
	const UDabdabaChatSubsystem* Chat = Sub<UDabdabaChatSubsystem>();
	TArray<UWidget*> Tabs = { UI.Button(DabdabaText::Get(TEXT("Chat.Tab.Notices")), [this]() { bNotices = true; Redraw(); }, bNotices ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline) };
	for (const EDabdabaChatKind Each : { EDabdabaChatKind::City, EDabdabaChatKind::Zone, EDabdabaChatKind::Crew, EDabdabaChatKind::FactionRadio, EDabdabaChatKind::PublicRadio, EDabdabaChatKind::Direct })
	{
		Tabs.Add(UI.Button(DabdabaText::Get(TabKey(Each)), [this, Each]() { Kind = Each; bNotices = false; Redraw(); }, !bNotices && Each == Kind ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline));
	}
	TArray<FDabdabaItem> Rows = { UI.Wrap(Tabs, 6.f) };
	if (bNotices || !Chat)
	{
		Rows.Add(FDabdabaItem(MainScroll(UI, BuildNotices(UI)), 1.f));
		return UI.Column(Rows);
	}
	if (Kind == EDabdabaChatKind::PublicRadio)
	{
		Rows.Add(UI.Row({ FDabdabaItem(UI.Input(DabdabaText::Get(TEXT("Chat.Frequency")), Frequency, [this](const FString& Text) { Frequency = Text; }, 5), 1.f),
			UI.Button(DabdabaText::Get(TEXT("Chat.Tune")), [this]()
			{
				UDabdabaChatSubsystem* Each = Sub<UDabdabaChatSubsystem>();
				const bool bOk = Each && Each->SetRadioFrequency(FCString::Atof(*Frequency));
				SetStatus(bOk ? DabdabaText::Format(TEXT("Chat.Tuned"), FText::FromString(Each->GetRadioFrequencyText())) : DabdabaText::Get(TEXT("Chat.BadFrequency")), !bOk);
				Redraw();
			}) }));
	}
	if (Kind == EDabdabaChatKind::Direct)
	{
		TArray<UWidget*> People;
		const UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer());
		for (const FDabdabaPhoneContact& Contact : Phone ? Phone->GetContacts() : TArray<FDabdabaPhoneContact>())
		{
			const FString Id = Contact.UserId;
			People.Add(UI.Button(FText::FromString(Contact.Name), [this, Id]()
			{
				Peer = Id;
				if (UDabdabaChatSubsystem* Each = Sub<UDabdabaChatSubsystem>())
				{
					Each->OpenDirect(Id);
				}
				Redraw();
			}, Id == Peer ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline));
		}
		Rows.Add(People.Num() > 0 ? static_cast<UWidget*>(UI.Wrap(People, 6.f)) : UI.Small(DabdabaText::Get(TEXT("Chat.NoContacts"))));
	}
	TArray<FDabdabaItem> Shown;
	const TArray<FDabdabaChatLine> Lines = Chat->GetLines(Kind, Peer);
	for (int32 Index = FMath::Max(0, Lines.Num() - ShownChatLines); Index < Lines.Num(); ++Index)
	{
		const FDabdabaChatLine& Line = Lines[Index];
		const FString Sender = Line.SenderId;
		const FString Name = Line.SenderName;
		UWidget* Bubble = UI.Column({ UI.Small(DabdabaText::Format(TEXT("Chat.Line"), FText::FromString(Name), TimeOf(Line.CreatedAtUnix)), EDabdabaUIColour::Muted), UI.Para(FText::FromString(Line.Text), EDabdabaUIColour::Paper) }, 1.f);
		// Tapping someone's line opens mute, block and report.
		Shown.Add(Line.bMine ? FDabdabaItem(UI.Box(Bubble, EDabdabaUIColour::MessageGreen), 0.f, HAlign_Right) : FDabdabaItem(UI.Tappable(Bubble, [this, Sender, Name]()
		{
			if (UDabdabaUIManager* Manager = GetManager())
			{
				Manager->OpenReport(Sender, Name);
			}
		}), 0.f, HAlign_Left));
	}
	if (Shown.Num() == 0)
	{
		Shown.Add(UI.Para(DabdabaText::Get(TEXT("Chat.Quiet"))));
	}
	UScrollBox* List = MainScroll(UI, UI.Column(Shown, 6.f));
	List->ScrollToEnd();
	Rows.Add(FDabdabaItem(List, 1.f));
	const bool bCan = Kind == EDabdabaChatKind::Direct ? !Peer.IsEmpty() : Chat->CanUse(Kind);
	const UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>();
	if (bCan && Settings && Settings->GetPrefs().bQuickPhrases)
	{
		TArray<FDabdabaItem> Quick;
		for (const FName Key : UDabdabaChatSubsystem::GetQuickPhraseKeys())
		{
			Quick.Add(UI.Button(DabdabaText::Get(Key), [this, Key]() { SendText(DabdabaText::Get(Key).ToString()); }));
		}
		Rows.Add(UI.Scroll(UI.Row(Quick, 6.f), true));
	}
	if (bCan)
	{
		UDabdabaInput* Box = UI.Input(DabdabaText::Get(TEXT("Chat.Hint")), Draft, [this](const FString& Text) { Draft = Text; }, 200);
		Box->OnSubmit = [this](const FString& Text) { Draft = Text; SendDraft(); };
		Rows.Add(UI.Row({ FDabdabaItem(Box, 1.f), UI.Button(DabdabaText::Get(TEXT("Chat.Send")), [this]() { SendDraft(); }, EDabdabaButtonStyle::Primary) }));
	}
	else
	{
		Rows.Add(UI.Small(SendProblem(EDabdabaChatSendResult::NoAccess)));
	}
	return UI.Column(Rows);
}

void UDabdabaContactsApp::OnShown()
{
	if (UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer()))
	{
		Phone->OnContactsChanged.AddUniqueDynamic(this, &UDabdabaContactsApp::HandleChanged);
		Phone->OnContactOffered.AddUniqueDynamic(this, &UDabdabaContactsApp::HandleOffered);
	}
}

void UDabdabaContactsApp::HandleChanged()
{
	Redraw();
}

void UDabdabaContactsApp::HandleOffered(const FDabdabaPhoneContact&)
{
	Redraw();
}

UWidget* UDabdabaContactsApp::BuildApp(const FDabdabaUI& UI)
{
	const UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer());
	if (!Phone)
	{
		return UI.Para(DabdabaText::Get(TEXT("Common.NoCharacter")));
	}
	TArray<FDabdabaItem> Rows;
	for (const FDabdabaPhoneContact& Offer : Phone->GetContactOffers())
	{
		const FDabdabaPhoneContact Copy = Offer;
		Rows.Add(UI.Marked(UI.Row({ FDabdabaItem(UI.Para(DabdabaText::Format(TEXT("Contacts.Offer"), FText::FromString(Offer.Name)), EDabdabaUIColour::Paper), 1.f, HAlign_Fill, VAlign_Center),
			UI.Button(DabdabaText::Get(TEXT("Contacts.Save")), [this, Copy]() { if (UDabdabaPhoneComponent* Each = UDabdabaPhoneComponent::Get(GetOwningPlayer())) { Each->SaveContact(Copy); } }, EDabdabaButtonStyle::Primary),
			UI.Button(DabdabaText::Get(TEXT("Contacts.NotNow")), [this, Copy]() { if (UDabdabaPhoneComponent* Each = UDabdabaPhoneComponent::Get(GetOwningPlayer())) { Each->DismissContactOffer(Copy.UserId); } Redraw(); }) }), EDabdabaUIColour::Teal));
	}
	for (const FDabdabaPhoneContact& Contact : Phone->GetContacts())
	{
		const FString Id = Contact.UserId;
		const FString Name = Contact.Name;
		Rows.Add(UI.Box(UI.Row({ FDabdabaItem(UI.Text(FText::FromString(Name), 16.f, EDabdabaUIColour::Paper, true), 1.f, HAlign_Fill, VAlign_Center),
			UI.Button(DabdabaText::Get(TEXT("Contacts.Message")), [this, Id]() { if (UDabdabaUIManager* Manager = GetManager()) { Manager->OpenApp(DabdabaPhoneApps::Messages, Id); } }, EDabdabaButtonStyle::Primary),
			UI.Button(DabdabaText::Get(TEXT("Contacts.Page")), [this, Id]() { if (UDabdabaUIManager* Manager = GetManager()) { Manager->OpenApp(DabdabaPhoneApps::Bahi, Id); } }),
			UI.Button(DabdabaText::Get(TEXT("Contacts.Safety")), [this, Id, Name]() { if (UDabdabaUIManager* Manager = GetManager()) { Manager->OpenReport(Id, Name); } }),
			UI.Button(DabdabaText::Get(TEXT("Contacts.Remove")), [this, Id]() { if (UDabdabaPhoneComponent* Each = UDabdabaPhoneComponent::Get(GetOwningPlayer())) { Each->RemoveContact(Id); } }) })));
	}
	if (Phone->GetContacts().Num() == 0)
	{
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("Contacts.Empty"))));
	}
	const ADabdabaCharacter* Me = GetDabdabaCharacter();
	TArray<UWidget*> Near;
	if (Me && GetWorld())
	{
		for (TActorIterator<ADabdabaCharacter> It(GetWorld()); It; ++It)
		{
			ADabdabaPlayerState* Other = *It != Me ? It->GetPlayerState<ADabdabaPlayerState>() : nullptr;
			if (Other && FVector::Dist(It->GetActorLocation(), Me->GetActorLocation()) <= UDabdabaPhoneComponent::ShareDistanceCm)
			{
				const TWeakObjectPtr<APlayerState> Weak = Other;
				Near.Add(UI.Button(Other->GetPublicName(), [this, Weak]()
				{
					UDabdabaPhoneComponent* Each = UDabdabaPhoneComponent::Get(GetOwningPlayer());
					if (Each && Weak.IsValid())
					{
						Each->ShareContact(Weak.Get());
						SetStatus(DabdabaText::Get(TEXT("Contacts.Shared")), false);
						Redraw();
					}
				}));
			}
		}
	}
	Rows.Add(UI.Section(DabdabaText::Get(TEXT("Contacts.Share"))));
	Rows.Add(Near.Num() > 0 ? static_cast<UWidget*>(UI.Wrap(Near)) : UI.Small(DabdabaText::Get(TEXT("Contacts.Nobody"))));
	return MainScroll(UI, UI.Column(Rows));
}

void UDabdabaChirpApp::OnShown()
{
	UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>();
	const UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>();
	if (!Backend || !Settings || Settings->GetPrefs().LastServerId.IsEmpty())
	{
		return;
	}
	Posts.Reset();
	ChannelId.Reset();
	Room = RoomFor(Settings->GetPrefs().LastServerId);
	Backend->OnChannelJoined.AddUniqueDynamic(this, &UDabdabaChirpApp::HandleJoined);
	Backend->OnChatMessage.AddUniqueDynamic(this, &UDabdabaChirpApp::HandleMessage);
	Backend->JoinChatChannel(Room, EDabdabaChatChannelType::Room, true);
}

void UDabdabaChirpApp::OnClosed()
{
	if (UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>())
	{
		Backend->OnChannelJoined.RemoveAll(this);
		Backend->OnChatMessage.RemoveAll(this);
		if (!ChannelId.IsEmpty())
		{
			Backend->LeaveChatChannel(ChannelId);
		}
	}
}

void UDabdabaChirpApp::HandleJoined(bool bOk, const FString& Target, const FString& ChannelIdOrReason)
{
	if (Target != Room)
	{
		return;
	}
	if (bOk)
	{
		ChannelId = ChannelIdOrReason;
	}
	else
	{
		SetStatus(DabdabaText::Reason(ChannelIdOrReason), true);
	}
	Redraw();
}

void UDabdabaChirpApp::HandleMessage(const FDabdabaChatMessage& Message)
{
	const UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>();
	const UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>();
	FDabdabaChatMessage Post = Message;
	if (ChannelId.IsEmpty() || Message.ChannelId != ChannelId || (Safety && Safety->IsTextHidden(Message.SenderId))
		|| !UDabdabaChatSubsystem::FilterText(Message.Text, !Settings || Settings->GetPrefs().bMaskProfanity, Post.Text)
		|| Posts.ContainsByPredicate([&Message](const FDabdabaChatMessage& Each) { return Each.MessageId == Message.MessageId; }))
	{
		return;
	}
	Posts.Add(Post);
	Posts.Sort([](const FDabdabaChatMessage& A, const FDabdabaChatMessage& B) { return A.CreatedAtUnix > B.CreatedAtUnix; });
	Posts.SetNum(FMath::Min(Posts.Num(), MaxPosts));
	Redraw();
}

void UDabdabaChirpApp::Post()
{
	UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>();
	const FString Text = Draft.TrimStartAndEnd();
	const double Now = FPlatformTime::Seconds();
	FString Clean;
	EDabdabaChatSendResult Result = EDabdabaChatSendResult::Sent;
	if (Text.IsEmpty())
	{
		Result = EDabdabaChatSendResult::Empty;
	}
	else if (Text.Len() > MaxPostLength)
	{
		Result = EDabdabaChatSendResult::TooLong;
	}
	else if (Now - LastPost < PostGapSeconds)
	{
		Result = EDabdabaChatSendResult::TooFast;
	}
	else if (!UDabdabaChatSubsystem::FilterText(Text, false, Clean))
	{
		Result = EDabdabaChatSendResult::Blocked;
	}
	else if (!Backend || ChannelId.IsEmpty() || !Backend->SendChatMessage(ChannelId, Text))
	{
		Result = EDabdabaChatSendResult::NotConnected;
	}
	if (Result == EDabdabaChatSendResult::Sent)
	{
		LastPost = Now;
		Draft.Reset();
		SetStatus(FText::GetEmpty(), false);
	}
	else
	{
		SetStatus(SendProblem(Result), true);
	}
	Redraw();
}

UWidget* UDabdabaChirpApp::BuildApp(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Rows = {
		UI.Row({ FDabdabaItem(UI.Input(DabdabaText::Get(TEXT("Chirp.Hint")), Draft, [this](const FString& Text) { Draft = Text; }, MaxPostLength), 1.f),
			UI.Button(DabdabaText::Get(TEXT("Chirp.Post")), [this]() { Post(); }, EDabdabaButtonStyle::Primary, 44.f, !ChannelId.IsEmpty()) }),
		UI.Small(DabdabaText::Get(TEXT("Chirp.Public"))) };
	TArray<FDabdabaItem> Feed;
	for (const FDabdabaChatMessage& Each : Posts)
	{
		const FString Sender = Each.SenderId;
		const FString Name = Each.SenderName;
		Feed.Add(UI.Tappable(UI.Column({ UI.Section(DabdabaText::Format(TEXT("Chat.Line"), FText::FromString(Name), TimeOf(Each.CreatedAtUnix)), EDabdabaUIColour::Teal), UI.Para(FText::FromString(Each.Text), EDabdabaUIColour::Paper, 15.f) }, 2.f), [this, Sender, Name]()
		{
			if (UDabdabaUIManager* Manager = GetManager())
			{
				Manager->OpenReport(Sender, Name);
			}
		}));
	}
	if (Posts.Num() == 0)
	{
		Feed.Add(UI.Para(DabdabaText::Get(ChannelId.IsEmpty() ? TEXT("Common.Loading") : TEXT("Chirp.Empty"))));
	}
	Rows.Add(FDabdabaItem(MainScroll(UI, UI.Column(Feed)), 1.f));
	return UI.Column(Rows);
}

FString UDabdabaCameraApp::PhotoFolder()
{
	return FPaths::ProjectSavedDir() / TEXT("Photos");
}

FString UDabdabaCameraApp::PhotoName(const FDateTime& When)
{
	return FString::Printf(TEXT("Dabdaba_%s.png"), *When.ToString(TEXT("%Y%m%d_%H%M%S")));
}

void UDabdabaCameraApp::ShowInterface(bool bShow)
{
	SetRenderOpacity(bShow ? 1.f : 0.f);
	const UDabdabaUIManager* Manager = GetManager();
	if (UDabdabaScreen* Hud = Manager ? Manager->FindScreen(UDabdabaHud::StaticClass()) : nullptr)
	{
		Hud->SetRenderOpacity(bShow ? 1.f : 0.f);
	}
}

void UDabdabaCameraApp::Shoot()
{
	if (SavedHandle.IsValid())
	{
		return;
	}
	IFileManager::Get().MakeDirectory(*PhotoFolder(), true);
	LastFile = PhotoFolder() / PhotoName(FDateTime::Now());
	ShowInterface(false);
	SavedHandle = FScreenshotRequest::OnScreenshotRequestProcessed().AddUObject(this, &UDabdabaCameraApp::HandleSaved);
	FScreenshotRequest::RequestScreenshot(LastFile, false, false);
}

void UDabdabaCameraApp::HandleSaved()
{
	FScreenshotRequest::OnScreenshotRequestProcessed().Remove(SavedHandle);
	SavedHandle.Reset();
	ShowInterface(true);
	Last = FImageUtils::ImportFileAsTexture2D(LastFile);
	SetStatus(DabdabaText::Get(Last ? TEXT("Camera.Saved") : TEXT("Camera.Failed")), Last == nullptr);
	Redraw();
}

void UDabdabaCameraApp::OnClosed()
{
	if (SavedHandle.IsValid())
	{
		FScreenshotRequest::OnScreenshotRequestProcessed().Remove(SavedHandle);
		SavedHandle.Reset();
	}
	ShowInterface(true);
}

UWidget* UDabdabaCameraApp::BuildApp(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Side = { UI.Button(DabdabaText::Get(TEXT("Camera.Shoot")), [this]() { Shoot(); }, EDabdabaButtonStyle::Primary, 64.f) };
	if (Last)
	{
		UImage* Picture = UI.Make<UImage>();
		Picture->SetBrushFromTexture(Last);
		Side.Add(UI.Sized(Picture, 150.f, 70.f));
	}
	return UI.Row({ FDabdabaItem(UI.Space(1.f), 1.f), FDabdabaItem(UI.Sized(UI.Column(Side), 150.f), 0.f, HAlign_Right, VAlign_Center) });
}
