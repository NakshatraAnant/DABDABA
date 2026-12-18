// See BharatSocialApps.h.

#include "UI/Apps/BharatSocialApps.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Character/BharatCharacter.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "Phone/BharatPhoneComponent.h"
#include "Social/BharatChatSubsystem.h"
#include "Social/BharatSafetySubsystem.h"
#include "UI/BharatClientSettings.h"
#include "UI/BharatHud.h"
#include "UI/BharatUIManager.h"
#include "UnrealClient.h"

namespace
{
	constexpr int32 ShownChatLines = 60;

	FText SendProblem(EBharatChatSendResult Result)
	{
		return BharatText::Get(TEXT("Chat.Error.") + StaticEnum<EBharatChatSendResult>()->GetNameStringByValue(static_cast<int64>(Result)));
	}

	FText TimeOf(int64 Unix)
	{
		// India has one time zone; players talk about evenings in the city, not UTC.
		const FDateTime Local = FDateTime::FromUnixTimestamp(Unix) + FTimespan(5, 30, 0);
		return FText::FromString(FString::Printf(TEXT("%02d:%02d"), Local.GetHour(), Local.GetMinute()));
	}
}

const TCHAR* UBharatMessagesApp::TabKey(EBharatChatKind InKind)
{
	switch (InKind)
	{
	case EBharatChatKind::City: return TEXT("Chat.Tab.City");
	case EBharatChatKind::Zone: return TEXT("Chat.Tab.Zone");
	case EBharatChatKind::Crew: return TEXT("Chat.Tab.Crew");
	case EBharatChatKind::FactionRadio: return TEXT("Chat.Tab.Faction");
	case EBharatChatKind::PublicRadio: return TEXT("Chat.Tab.Radio");
	default: return TEXT("Chat.Tab.Direct");
	}
}

void UBharatMessagesApp::OnShown()
{
	if (UBharatChatSubsystem* Chat = Sub<UBharatChatSubsystem>())
	{
		Chat->OnLine.AddUniqueDynamic(this, &UBharatMessagesApp::HandleLine);
		Frequency = Chat->GetRadioFrequencyText();
	}
	if (UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer()))
	{
		Phone->OnNotified.AddUniqueDynamic(this, &UBharatMessagesApp::HandleNotified);
	}
	if (!Argument.IsEmpty())
	{
		Kind = EBharatChatKind::Direct;
		Peer = Argument;
		bNotices = false;
		if (UBharatChatSubsystem* Chat = Sub<UBharatChatSubsystem>())
		{
			Chat->OpenDirect(Peer);
		}
	}
}

void UBharatMessagesApp::OnClosed()
{
	if (UBharatChatSubsystem* Chat = Sub<UBharatChatSubsystem>())
	{
		Chat->OnLine.RemoveAll(this);
	}
	if (UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer()))
	{
		Phone->OnNotified.RemoveAll(this);
	}
}

void UBharatMessagesApp::HandleLine(const FBharatChatLine&)
{
	Redraw();
}

void UBharatMessagesApp::HandleNotified(const FBharatPhoneNotificationEntry&)
{
	Redraw();
}

void UBharatMessagesApp::SendText(const FString& Text)
{
	UBharatChatSubsystem* Chat = Sub<UBharatChatSubsystem>();
	if (!Chat)
	{
		return;
	}
	const EBharatChatSendResult Result = Kind == EBharatChatKind::Direct ? Chat->SendDirect(Peer, Text) : Chat->Send(Kind, Text);
	if (Result == EBharatChatSendResult::Sent)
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

void UBharatMessagesApp::SendDraft()
{
	SendText(Draft);
}

UWidget* UBharatMessagesApp::BuildNotices(const FBharatUI& UI)
{
	const UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer());
	TArray<FBharatPhoneNotificationEntry> All = Phone ? Phone->GetHistory() : TArray<FBharatPhoneNotificationEntry>();
	All.Sort([](const FBharatPhoneNotificationEntry& A, const FBharatPhoneNotificationEntry& B) { return A.Id > B.Id; });
	TArray<FBharatItem> Rows;
	for (const FBharatPhoneNotificationEntry& Entry : All)
	{
		const int32 Id = Entry.Id;
		Rows.Add(UI.Tappable(UI.Column({ UI.Text(Entry.Notification.Title, 15.f, Entry.bRead ? EBharatUIColour::Muted : EBharatUIColour::Paper, true), UI.Para(Entry.Notification.Body) }, 2.f), [this, Id]()
		{
			if (UBharatPhoneComponent* Each = UBharatPhoneComponent::Get(GetOwningPlayer()))
			{
				Each->OpenNotification(Id);
			}
			Redraw();
		}));
	}
	return All.Num() > 0 ? static_cast<UWidget*>(UI.Column(Rows)) : UI.Para(BharatText::Get(TEXT("Chat.NoNotices")));
}

UWidget* UBharatMessagesApp::BuildApp(const FBharatUI& UI)
{
	const UBharatChatSubsystem* Chat = Sub<UBharatChatSubsystem>();
	TArray<UWidget*> Tabs = { UI.Button(BharatText::Get(TEXT("Chat.Tab.Notices")), [this]() { bNotices = true; Redraw(); }, bNotices ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline) };
	for (const EBharatChatKind Each : { EBharatChatKind::City, EBharatChatKind::Zone, EBharatChatKind::Crew, EBharatChatKind::FactionRadio, EBharatChatKind::PublicRadio, EBharatChatKind::Direct })
	{
		Tabs.Add(UI.Button(BharatText::Get(TabKey(Each)), [this, Each]() { Kind = Each; bNotices = false; Redraw(); }, !bNotices && Each == Kind ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline));
	}
	TArray<FBharatItem> Rows = { UI.Wrap(Tabs, 6.f) };
	if (bNotices || !Chat)
	{
		Rows.Add(FBharatItem(MainScroll(UI, BuildNotices(UI)), 1.f));
		return UI.Column(Rows);
	}
	if (Kind == EBharatChatKind::PublicRadio)
	{
		Rows.Add(UI.Row({ FBharatItem(UI.Input(BharatText::Get(TEXT("Chat.Frequency")), Frequency, [this](const FString& Text) { Frequency = Text; }, 5), 1.f),
			UI.Button(BharatText::Get(TEXT("Chat.Tune")), [this]()
			{
				UBharatChatSubsystem* Each = Sub<UBharatChatSubsystem>();
				const bool bOk = Each && Each->SetRadioFrequency(FCString::Atof(*Frequency));
				SetStatus(bOk ? BharatText::Format(TEXT("Chat.Tuned"), FText::FromString(Each->GetRadioFrequencyText())) : BharatText::Get(TEXT("Chat.BadFrequency")), !bOk);
				Redraw();
			}) }));
	}
	if (Kind == EBharatChatKind::Direct)
	{
		TArray<UWidget*> People;
		const UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer());
		for (const FBharatPhoneContact& Contact : Phone ? Phone->GetContacts() : TArray<FBharatPhoneContact>())
		{
			const FString Id = Contact.UserId;
			People.Add(UI.Button(FText::FromString(Contact.Name), [this, Id]()
			{
				Peer = Id;
				if (UBharatChatSubsystem* Each = Sub<UBharatChatSubsystem>())
				{
					Each->OpenDirect(Id);
				}
				Redraw();
			}, Id == Peer ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline));
		}
		Rows.Add(People.Num() > 0 ? static_cast<UWidget*>(UI.Wrap(People, 6.f)) : UI.Small(BharatText::Get(TEXT("Chat.NoContacts"))));
	}
	TArray<FBharatItem> Shown;
	const TArray<FBharatChatLine> Lines = Chat->GetLines(Kind, Peer);
	for (int32 Index = FMath::Max(0, Lines.Num() - ShownChatLines); Index < Lines.Num(); ++Index)
	{
		const FBharatChatLine& Line = Lines[Index];
		const FString Sender = Line.SenderId;
		const FString Name = Line.SenderName;
		UWidget* Bubble = UI.Column({ UI.Small(BharatText::Format(TEXT("Chat.Line"), FText::FromString(Name), TimeOf(Line.CreatedAtUnix)), EBharatUIColour::Muted), UI.Para(FText::FromString(Line.Text), EBharatUIColour::Paper) }, 1.f);
		// Tapping someone's line opens mute, block and report.
		Shown.Add(Line.bMine ? FBharatItem(UI.Box(Bubble, EBharatUIColour::MessageGreen), 0.f, HAlign_Right) : FBharatItem(UI.Tappable(Bubble, [this, Sender, Name]()
		{
			if (UBharatUIManager* Manager = GetManager())
			{
				Manager->OpenReport(Sender, Name);
			}
		}), 0.f, HAlign_Left));
	}
	if (Shown.Num() == 0)
	{
		Shown.Add(UI.Para(BharatText::Get(TEXT("Chat.Quiet"))));
	}
	UScrollBox* List = MainScroll(UI, UI.Column(Shown, 6.f));
	List->ScrollToEnd();
	Rows.Add(FBharatItem(List, 1.f));
	const bool bCan = Kind == EBharatChatKind::Direct ? !Peer.IsEmpty() : Chat->CanUse(Kind);
	const UBharatClientSettings* Settings = Sub<UBharatClientSettings>();
	if (bCan && Settings && Settings->GetPrefs().bQuickPhrases)
	{
		TArray<FBharatItem> Quick;
		for (const FName Key : UBharatChatSubsystem::GetQuickPhraseKeys())
		{
			Quick.Add(UI.Button(BharatText::Get(Key), [this, Key]() { SendText(BharatText::Get(Key).ToString()); }));
		}
		Rows.Add(UI.Scroll(UI.Row(Quick, 6.f), true));
	}
	if (bCan)
	{
		UBharatInput* Box = UI.Input(BharatText::Get(TEXT("Chat.Hint")), Draft, [this](const FString& Text) { Draft = Text; }, 200);
		Box->OnSubmit = [this](const FString& Text) { Draft = Text; SendDraft(); };
		Rows.Add(UI.Row({ FBharatItem(Box, 1.f), UI.Button(BharatText::Get(TEXT("Chat.Send")), [this]() { SendDraft(); }, EBharatButtonStyle::Primary) }));
	}
	else
	{
		Rows.Add(UI.Small(SendProblem(EBharatChatSendResult::NoAccess)));
	}
	return UI.Column(Rows);
}

void UBharatContactsApp::OnShown()
{
	if (UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer()))
	{
		Phone->OnContactsChanged.AddUniqueDynamic(this, &UBharatContactsApp::HandleChanged);
		Phone->OnContactOffered.AddUniqueDynamic(this, &UBharatContactsApp::HandleOffered);
	}
}

void UBharatContactsApp::HandleChanged()
{
	Redraw();
}

void UBharatContactsApp::HandleOffered(const FBharatPhoneContact&)
{
	Redraw();
}

UWidget* UBharatContactsApp::BuildApp(const FBharatUI& UI)
{
	const UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer());
	if (!Phone)
	{
		return UI.Para(BharatText::Get(TEXT("Common.NoCharacter")));
	}
	TArray<FBharatItem> Rows;
	for (const FBharatPhoneContact& Offer : Phone->GetContactOffers())
	{
		const FBharatPhoneContact Copy = Offer;
		Rows.Add(UI.Marked(UI.Row({ FBharatItem(UI.Para(BharatText::Format(TEXT("Contacts.Offer"), FText::FromString(Offer.Name)), EBharatUIColour::Paper), 1.f, HAlign_Fill, VAlign_Center),
			UI.Button(BharatText::Get(TEXT("Contacts.Save")), [this, Copy]() { if (UBharatPhoneComponent* Each = UBharatPhoneComponent::Get(GetOwningPlayer())) { Each->SaveContact(Copy); } }, EBharatButtonStyle::Primary),
			UI.Button(BharatText::Get(TEXT("Contacts.NotNow")), [this, Copy]() { if (UBharatPhoneComponent* Each = UBharatPhoneComponent::Get(GetOwningPlayer())) { Each->DismissContactOffer(Copy.UserId); } Redraw(); }) }), EBharatUIColour::Teal));
	}
	for (const FBharatPhoneContact& Contact : Phone->GetContacts())
	{
		const FString Id = Contact.UserId;
		const FString Name = Contact.Name;
		Rows.Add(UI.Box(UI.Row({ FBharatItem(UI.Text(FText::FromString(Name), 16.f, EBharatUIColour::Paper, true), 1.f, HAlign_Fill, VAlign_Center),
			UI.Button(BharatText::Get(TEXT("Contacts.Message")), [this, Id]() { if (UBharatUIManager* Manager = GetManager()) { Manager->OpenApp(BharatPhoneApps::Messages, Id); } }, EBharatButtonStyle::Primary),
			UI.Button(BharatText::Get(TEXT("Contacts.Safety")), [this, Id, Name]() { if (UBharatUIManager* Manager = GetManager()) { Manager->OpenReport(Id, Name); } }),
			UI.Button(BharatText::Get(TEXT("Contacts.Remove")), [this, Id]() { if (UBharatPhoneComponent* Each = UBharatPhoneComponent::Get(GetOwningPlayer())) { Each->RemoveContact(Id); } }) })));
	}
	if (Phone->GetContacts().Num() == 0)
	{
		Rows.Add(UI.Para(BharatText::Get(TEXT("Contacts.Empty"))));
	}
	const ABharatCharacter* Me = GetBharatCharacter();
	TArray<UWidget*> Near;
	if (Me && GetWorld())
	{
		for (TActorIterator<ABharatCharacter> It(GetWorld()); It; ++It)
		{
			ABharatPlayerState* Other = *It != Me ? It->GetPlayerState<ABharatPlayerState>() : nullptr;
			if (Other && FVector::Dist(It->GetActorLocation(), Me->GetActorLocation()) <= UBharatPhoneComponent::ShareDistanceCm)
			{
				const TWeakObjectPtr<APlayerState> Weak = Other;
				Near.Add(UI.Button(Other->GetPublicName(), [this, Weak]()
				{
					UBharatPhoneComponent* Each = UBharatPhoneComponent::Get(GetOwningPlayer());
					if (Each && Weak.IsValid())
					{
						Each->ShareContact(Weak.Get());
						SetStatus(BharatText::Get(TEXT("Contacts.Shared")), false);
						Redraw();
					}
				}));
			}
		}
	}
	Rows.Add(UI.Section(BharatText::Get(TEXT("Contacts.Share"))));
	Rows.Add(Near.Num() > 0 ? static_cast<UWidget*>(UI.Wrap(Near)) : UI.Small(BharatText::Get(TEXT("Contacts.Nobody"))));
	return MainScroll(UI, UI.Column(Rows));
}

void UBharatChirpApp::OnShown()
{
	UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>();
	const UBharatClientSettings* Settings = Sub<UBharatClientSettings>();
	if (!Backend || !Settings || Settings->GetPrefs().LastServerId.IsEmpty())
	{
		return;
	}
	Posts.Reset();
	ChannelId.Reset();
	Room = RoomFor(Settings->GetPrefs().LastServerId);
	Backend->OnChannelJoined.AddUniqueDynamic(this, &UBharatChirpApp::HandleJoined);
	Backend->OnChatMessage.AddUniqueDynamic(this, &UBharatChirpApp::HandleMessage);
	Backend->JoinChatChannel(Room, EBharatChatChannelType::Room, true);
}

void UBharatChirpApp::OnClosed()
{
	if (UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>())
	{
		Backend->OnChannelJoined.RemoveAll(this);
		Backend->OnChatMessage.RemoveAll(this);
		if (!ChannelId.IsEmpty())
		{
			Backend->LeaveChatChannel(ChannelId);
		}
	}
}

void UBharatChirpApp::HandleJoined(bool bOk, const FString& Target, const FString& ChannelIdOrReason)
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
		SetStatus(BharatText::Reason(ChannelIdOrReason), true);
	}
	Redraw();
}

void UBharatChirpApp::HandleMessage(const FBharatChatMessage& Message)
{
	const UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>();
	const UBharatClientSettings* Settings = Sub<UBharatClientSettings>();
	FBharatChatMessage Post = Message;
	if (ChannelId.IsEmpty() || Message.ChannelId != ChannelId || (Safety && Safety->IsTextHidden(Message.SenderId))
		|| !UBharatChatSubsystem::FilterText(Message.Text, !Settings || Settings->GetPrefs().bMaskProfanity, Post.Text)
		|| Posts.ContainsByPredicate([&Message](const FBharatChatMessage& Each) { return Each.MessageId == Message.MessageId; }))
	{
		return;
	}
	Posts.Add(Post);
	Posts.Sort([](const FBharatChatMessage& A, const FBharatChatMessage& B) { return A.CreatedAtUnix > B.CreatedAtUnix; });
	Posts.SetNum(FMath::Min(Posts.Num(), MaxPosts));
	Redraw();
}

void UBharatChirpApp::Post()
{
	UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>();
	const FString Text = Draft.TrimStartAndEnd();
	const double Now = FPlatformTime::Seconds();
	FString Clean;
	EBharatChatSendResult Result = EBharatChatSendResult::Sent;
	if (Text.IsEmpty())
	{
		Result = EBharatChatSendResult::Empty;
	}
	else if (Text.Len() > MaxPostLength)
	{
		Result = EBharatChatSendResult::TooLong;
	}
	else if (Now - LastPost < PostGapSeconds)
	{
		Result = EBharatChatSendResult::TooFast;
	}
	else if (!UBharatChatSubsystem::FilterText(Text, false, Clean))
	{
		Result = EBharatChatSendResult::Blocked;
	}
	else if (!Backend || ChannelId.IsEmpty() || !Backend->SendChatMessage(ChannelId, Text))
	{
		Result = EBharatChatSendResult::NotConnected;
	}
	if (Result == EBharatChatSendResult::Sent)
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

UWidget* UBharatChirpApp::BuildApp(const FBharatUI& UI)
{
	TArray<FBharatItem> Rows = {
		UI.Row({ FBharatItem(UI.Input(BharatText::Get(TEXT("Chirp.Hint")), Draft, [this](const FString& Text) { Draft = Text; }, MaxPostLength), 1.f),
			UI.Button(BharatText::Get(TEXT("Chirp.Post")), [this]() { Post(); }, EBharatButtonStyle::Primary, 44.f, !ChannelId.IsEmpty()) }),
		UI.Small(BharatText::Get(TEXT("Chirp.Public"))) };
	TArray<FBharatItem> Feed;
	for (const FBharatChatMessage& Each : Posts)
	{
		const FString Sender = Each.SenderId;
		const FString Name = Each.SenderName;
		Feed.Add(UI.Tappable(UI.Column({ UI.Section(BharatText::Format(TEXT("Chat.Line"), FText::FromString(Name), TimeOf(Each.CreatedAtUnix)), EBharatUIColour::Teal), UI.Para(FText::FromString(Each.Text), EBharatUIColour::Paper, 15.f) }, 2.f), [this, Sender, Name]()
		{
			if (UBharatUIManager* Manager = GetManager())
			{
				Manager->OpenReport(Sender, Name);
			}
		}));
	}
	if (Posts.Num() == 0)
	{
		Feed.Add(UI.Para(BharatText::Get(ChannelId.IsEmpty() ? TEXT("Common.Loading") : TEXT("Chirp.Empty"))));
	}
	Rows.Add(FBharatItem(MainScroll(UI, UI.Column(Feed)), 1.f));
	return UI.Column(Rows);
}

FString UBharatCameraApp::PhotoFolder()
{
	return FPaths::ProjectSavedDir() / TEXT("Photos");
}

FString UBharatCameraApp::PhotoName(const FDateTime& When)
{
	return FString::Printf(TEXT("Bharat_%s.png"), *When.ToString(TEXT("%Y%m%d_%H%M%S")));
}

void UBharatCameraApp::ShowInterface(bool bShow)
{
	SetRenderOpacity(bShow ? 1.f : 0.f);
	const UBharatUIManager* Manager = GetManager();
	if (UBharatScreen* Hud = Manager ? Manager->FindScreen(UBharatHud::StaticClass()) : nullptr)
	{
		Hud->SetRenderOpacity(bShow ? 1.f : 0.f);
	}
}

void UBharatCameraApp::Shoot()
{
	if (SavedHandle.IsValid())
	{
		return;
	}
	IFileManager::Get().MakeDirectory(*PhotoFolder(), true);
	LastFile = PhotoFolder() / PhotoName(FDateTime::Now());
	ShowInterface(false);
	SavedHandle = FScreenshotRequest::OnScreenshotRequestProcessed().AddUObject(this, &UBharatCameraApp::HandleSaved);
	FScreenshotRequest::RequestScreenshot(LastFile, false, false);
}

void UBharatCameraApp::HandleSaved()
{
	FScreenshotRequest::OnScreenshotRequestProcessed().Remove(SavedHandle);
	SavedHandle.Reset();
	ShowInterface(true);
	Last = FImageUtils::ImportFileAsTexture2D(LastFile);
	SetStatus(BharatText::Get(Last ? TEXT("Camera.Saved") : TEXT("Camera.Failed")), Last == nullptr);
	Redraw();
}

void UBharatCameraApp::OnClosed()
{
	if (SavedHandle.IsValid())
	{
		FScreenshotRequest::OnScreenshotRequestProcessed().Remove(SavedHandle);
		SavedHandle.Reset();
	}
	ShowInterface(true);
}

UWidget* UBharatCameraApp::BuildApp(const FBharatUI& UI)
{
	TArray<FBharatItem> Side = { UI.Button(BharatText::Get(TEXT("Camera.Shoot")), [this]() { Shoot(); }, EBharatButtonStyle::Primary, 64.f) };
	if (Last)
	{
		UImage* Picture = UI.Make<UImage>();
		Picture->SetBrushFromTexture(Last);
		Side.Add(UI.Sized(Picture, 150.f, 70.f));
	}
	return UI.Row({ FBharatItem(UI.Space(1.f), 1.f), FBharatItem(UI.Sized(UI.Column(Side), 150.f), 0.f, HAlign_Right, VAlign_Center) });
}
