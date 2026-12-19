// See DabdabaFrontScreens.h.

#include "UI/DabdabaFrontScreens.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Core/DabdabaSettings.h"
#include "Engine/Texture2D.h"
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaServerTravelSubsystem.h"
#include "Platform/DabdabaConsentSubsystem.h"
#include "Platform/DabdabaPlatformTypes.h"
#include "Platform/DabdabaRemoteConfigSubsystem.h"
#include "UI/DabdabaClientSettings.h"
#include "UI/DabdabaCreatorScreen.h"
#include "UI/DabdabaUIManager.h"

namespace
{
	FText PendingTitleProblem;
	constexpr int32 MinimumAge = 16;

	/** The address of a city server, from remote config. Empty uses the default in the network settings. */
	FString CityAddressFor(const UDabdabaRemoteConfigSubsystem* Config, const FString& ServerId)
	{
		return Config ? Config->GetString(FName(*(TEXT("city_address_") + ServerId)), FString()) : FString();
	}
}

void UDabdabaTitleScreen::SetPendingProblem(const FText& InProblem)
{
	PendingTitleProblem = InProblem;
}

void UDabdabaTitleScreen::ShowProblem(const FText& InProblem)
{
	Problem = InProblem;
	Redraw();
}

void UDabdabaTitleScreen::OnShown()
{
	if (!PendingTitleProblem.IsEmpty())
	{
		Problem = PendingTitleProblem;
		PendingTitleProblem = FText::GetEmpty();
	}
	if (const ADabdabaPlayerController* Controller = GetDabdabaController(); Controller && Problem.IsEmpty())
	{
		Problem = Controller->GetLastKickReason();
	}
	UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>();
	if (!Backend)
	{
		return;
	}
	Backend->OnLoginStateChanged.AddUniqueDynamic(this, &UDabdabaTitleScreen::HandleLogin);
	Backend->OnCharactersListed.AddUniqueDynamic(this, &UDabdabaTitleScreen::HandleCharacters);
	if (const UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>())
	{
		ChosenServer = Settings->GetPrefs().LastServerId;
	}
	if (Backend->GetLoginState() == EDabdabaLoginState::Ready)
	{
		Backend->ListCharacters();
	}
	else if (Backend->GetLoginState() == EDabdabaLoginState::SignedOut)
	{
		Backend->TryResumeSession();
	}
	Redraw();
}

void UDabdabaTitleScreen::OnClosed()
{
	if (UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>())
	{
		Backend->OnLoginStateChanged.RemoveAll(this);
		Backend->OnCharactersListed.RemoveAll(this);
	}
}

void UDabdabaTitleScreen::HandleLogin(EDabdabaLoginState NewState, const FString& Reason)
{
	if (NewState == EDabdabaLoginState::Ready)
	{
		Problem = FText::GetEmpty();
		if (UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>())
		{
			Backend->ListCharacters();
		}
	}
	else if (NewState == EDabdabaLoginState::Failed)
	{
		Problem = DabdabaText::Reason(Reason);
	}
	Redraw();
}

void UDabdabaTitleScreen::HandleCharacters(bool bOk, const TArray<FDabdabaCharacterSummary>& InCharacters)
{
	bCharactersKnown = bOk;
	if (bOk)
	{
		Characters = InCharacters;
	}
	else
	{
		Problem = DabdabaText::Get(TEXT("Title.CharactersFailed"));
	}
	Redraw();
}

const FDabdabaCharacterSummary* UDabdabaTitleScreen::CharacterOn(const FString& ServerId) const
{
	return Characters.FindByPredicate([&ServerId](const FDabdabaCharacterSummary& Character) { return Character.ServerId == ServerId; });
}

UWidget* UDabdabaTitleScreen::Build(const FDabdabaUI& UI)
{
	const UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>();
	const EDabdabaLoginState State = Backend ? Backend->GetLoginState() : EDabdabaLoginState::SignedOut;

	UBorder* Art = UI.Box(nullptr, EDabdabaUIColour::Violet, 0.f, FMargin(0.f));
	if (UTexture2D* Picture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Art/T_TitleArt.T_TitleArt"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(Picture);
		Art->SetBrush(Brush);
	}
	UWidget* Left = UI.Column({
		UI.Heading(DabdabaText::Get(TEXT("Title.Name")), 72.f),
		UI.Text(DabdabaText::Get(TEXT("Title.Tagline")), 18.f),
		UI.Row({ FDabdabaItem(UI.Box(UI.Text(FText::FromString(TEXT("16+")), 14.f, EDabdabaUIColour::Paper, true), EDabdabaUIColour::Clear, 0.f, FMargin(8.f, 2.f), EDabdabaUIColour::Paper, 2.f)),
			FDabdabaItem(UI.Small(DabdabaText::Get(TEXT("Title.Rating")), EDabdabaUIColour::Paper), 1.f, HAlign_Fill, VAlign_Center) }) }, 6.f);

	TArray<FDabdabaItem> Right;
	if (!Problem.IsEmpty())
	{
		Right.Add(UI.Marked(UI.Para(Problem, EDabdabaUIColour::Paper), EDabdabaUIColour::Siren));
	}
	Right.Add(State == EDabdabaLoginState::Ready ? BuildServers(UI) : BuildSignIn(UI));

	UCanvasPanel* Panel = UI.Panel();
	FDabdabaUI::PlaceFull(Panel, Art);
	FDabdabaUI::Place(Panel, Left, FVector2D(0, 0), FVector2D(0, 0), FVector2D(28, 28), FVector2D(380, 260));
	FDabdabaUI::Place(Panel, UI.Sized(UI.Box(UI.Column(Right), EDabdabaUIColour::Panel, 12.f, FMargin(14.f)), 310.f), FVector2D(1, 0), FVector2D(1, 0), FVector2D(-24, 24));
	FString Version;
	GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Version, GGameIni);
	FDabdabaUI::Place(Panel, UI.Small(DabdabaText::Format(TEXT("Title.Version"), FText::FromString(Version))), FVector2D(0, 1), FVector2D(0, 1), FVector2D(28, -14));
	return Panel;
}

UWidget* UDabdabaTitleScreen::BuildSignIn(const FDabdabaUI& UI)
{
	UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>();
	const EDabdabaLoginState State = Backend ? Backend->GetLoginState() : EDabdabaLoginState::SignedOut;
	if (State == EDabdabaLoginState::Authenticating || State == EDabdabaLoginState::Bootstrapping)
	{
		return UI.Para(DabdabaText::Get(TEXT("Title.SigningIn")), EDabdabaUIColour::Paper);
	}
	TWeakObjectPtr<UDabdabaBackendSubsystem> Weak = Backend;
	return UI.Column({
		UI.Section(DabdabaText::Get(TEXT("Title.SignIn"))),
		UI.Button(DabdabaText::Get(TEXT("Title.Google")), [this, Weak]() { Problem = FText::GetEmpty(); if (Weak.IsValid()) { Weak->StartGoogleLogin(); } Redraw(); }, EDabdabaButtonStyle::Primary),
		UI.Button(DabdabaText::Get(TEXT("Title.Guest")), [this, Weak]() { Problem = FText::GetEmpty(); if (Weak.IsValid()) { Weak->StartGuestLogin(); } Redraw(); }),
		UI.Small(DabdabaText::Get(TEXT("Title.GuestNote"))) });
}

UWidget* UDabdabaTitleScreen::BuildServers(const FDabdabaUI& UI)
{
	if (!bCharactersKnown)
	{
		return UI.Column({ UI.Para(DabdabaText::Get(TEXT("Common.Loading"))), UI.Button(DabdabaText::Get(TEXT("Common.TryAgain")), [this]()
		{
			if (UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>())
			{
				Backend->ListCharacters();
			}
		}) });
	}
	TArray<FDabdabaItem> Rows;
	Rows.Add(UI.Section(DabdabaText::Get(TEXT("Title.ChooseServer"))));
	const TArray<FDabdabaCityServerEntry>& Servers = UDabdabaSettings::Get()->CityServers;
	const bool bChosenOpen = Servers.ContainsByPredicate([this](const FDabdabaCityServerEntry& Entry) { return Entry.ServerId == ChosenServer && Entry.ClosedReason.IsEmpty(); });
	if (!bChosenOpen)
	{
		const FDabdabaCityServerEntry* First = Servers.FindByPredicate([](const FDabdabaCityServerEntry& Entry) { return Entry.ClosedReason.IsEmpty(); });
		ChosenServer = First ? First->ServerId : FString();
	}
	for (const FDabdabaCityServerEntry& Entry : Servers)
	{
		const bool bOpen = Entry.ClosedReason.IsEmpty();
		const FDabdabaCharacterSummary* Character = CharacterOn(Entry.ServerId);
		const FText Note = !bOpen ? Entry.ClosedReason : (Character ? DabdabaText::Format(TEXT("Title.CharacterLevel"), FText::FromString(Character->Name), Character->Level) : DabdabaText::Get(TEXT("Title.NewHere")));
		UDabdabaButton* Button = UI.Tappable(UI.Row({
			FDabdabaItem(UI.Text(Entry.DisplayName, 14.f, bOpen ? EDabdabaUIColour::Paper : EDabdabaUIColour::Muted, true), 1.f, HAlign_Left, VAlign_Center),
			FDabdabaItem(UI.Small(Note), 0.f, HAlign_Right, VAlign_Center) }),
			[this, Id = Entry.ServerId]() { ChosenServer = Id; Redraw(); }, Entry.ServerId == ChosenServer ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Row, FMargin(12.f, 11.f));
		Button->SetIsEnabled(bOpen);
		Rows.Add(Button);
	}
	if (!ChosenServer.IsEmpty())
	{
		const FDabdabaCharacterSummary* Character = CharacterOn(ChosenServer);
		Rows.Add(UI.Button(Character ? DabdabaText::Format(TEXT("Title.PlayAs"), FText::FromString(Character->Name)) : DabdabaText::Get(TEXT("Title.Create")), [this]() { Play(); }, EDabdabaButtonStyle::Primary));
	}
	else
	{
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("Title.NoServers"))));
	}
	return UI.Column(Rows);
}

void UDabdabaTitleScreen::Play()
{
	UDabdabaUIManager* Manager = GetManager();
	if (UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>())
	{
		FDabdabaClientPrefs Prefs = Settings->GetPrefs();
		Prefs.LastServerId = ChosenServer;
		Settings->SetPrefs(Prefs);
	}
	const FDabdabaCharacterSummary* Character = CharacterOn(ChosenServer);
	if (!Manager)
	{
		return;
	}
	if (!Character)
	{
		Manager->OpenScreen(UDabdabaCreatorScreen::StaticClass(), ChosenServer, 10);
		return;
	}
	if (UDabdabaServerTravelSubsystem* Travel = Sub<UDabdabaServerTravelSubsystem>())
	{
		const FString Address = CityAddressFor(Sub<UDabdabaRemoteConfigSubsystem>(), ChosenServer);
		const FString CharacterId = Character->CharacterId;
		// Travelling first: a refusal arrives at once and must be able to cancel it.
		Manager->SetTravelling(true);
		Travel->JoinCity(Address, CharacterId);
	}
}

bool UDabdabaAgeGateScreen::IsPlausibleYear(const FString& Text, int32 CurrentYear, int32& OutYear)
{
	OutYear = 0;
	if (Text.Len() != 4 || !Text.IsNumeric())
	{
		return false;
	}
	OutYear = FCString::Atoi(*Text);
	return OutYear >= CurrentYear - 120 && OutYear <= CurrentYear;
}

void UDabdabaAgeGateScreen::Submit()
{
	int32 Year = 0;
	if (!IsPlausibleYear(YearText, FDateTime::UtcNow().GetYear(), Year))
	{
		SetStatus(DabdabaText::Get(TEXT("Age.BadYear")), true);
		return;
	}
	// Someone who cannot have turned 16 yet stops here, before any consent is asked or data sent. The server checks again.
	if (FDateTime::UtcNow().GetYear() - Year < MinimumAge)
	{
		bRefused = true;
		YearText.Reset();
		Redraw();
		return;
	}
	UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>();
	if (UDabdabaConsentSubsystem* Consent = Sub<UDabdabaConsentSubsystem>())
	{
		// First, because SubmitAgeGate opens the consent screen straight away.
		Consent->NoteDeclaredBirthYear(Year);
	}
	if (Backend && !Backend->SubmitAgeGate(Year))
	{
		SetStatus(DabdabaText::Get(TEXT("Age.BadYear")), true);
	}
}

UWidget* UDabdabaAgeGateScreen::Build(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Items;
	if (bRefused)
	{
		Items.Add(UI.Heading(DabdabaText::Get(TEXT("Age.RefusedTitle")), 34.f));
		Items.Add(UI.Para(DabdabaText::Get(TEXT("Age.RefusedBody"))));
	}
	else
	{
		Items.Add(UI.Heading(DabdabaText::Get(TEXT("Age.Title")), 34.f));
		Items.Add(UI.Para(DabdabaText::Get(TEXT("Age.Body"))));
		UDabdabaInput* Year = UI.Input(DabdabaText::Get(TEXT("Age.Hint")), YearText, [this](const FString& Value) { YearText = Value.TrimStartAndEnd(); }, 4);
		Year->KeyboardType = EVirtualKeyboardType::Number;
		Items.Add(Year);
		Items.Add(StatusLine(UI));
		Items.Add(UI.Button(DabdabaText::Get(TEXT("Common.Continue")), [this]() { Submit(); }, EDabdabaButtonStyle::Primary));
	}
	return UI.Stack({ FDabdabaItem(UI.Sized(UI.Column(Items, 12.f), 440.f), 0.f, HAlign_Center, VAlign_Center) });
}

void UDabdabaConsentScreen::Submit(bool bAnalyticsOn, bool bCrashOn, bool bAdsOn)
{
	if (UDabdabaConsentSubsystem* Consent = Sub<UDabdabaConsentSubsystem>())
	{
		bSent = true;
		Consent->SetConsent(bAnalyticsOn, bCrashOn, bAdsOn);
		SetStatus(DabdabaText::Get(TEXT("Consent.Saving")), false);
	}
}

bool UDabdabaConsentScreen::CanTrack() const
{
	const UDabdabaConsentSubsystem* Consent = Sub<UDabdabaConsentSubsystem>();
	return Consent && Consent->CanOfferTracking();
}

UWidget* UDabdabaConsentScreen::Build(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Options;
	if (CanTrack())
	{
		Options.Add(UI.Toggle(DabdabaText::Get(TEXT("Consent.Analytics")), bAnalytics, [this](bool b) { bAnalytics = b; Redraw(); }));
		Options.Add(UI.Toggle(DabdabaText::Get(TEXT("Consent.Ads")), bAds, [this](bool b) { bAds = b; Redraw(); }));
	}
	else
	{
		// Under 18 nothing is tracked, so there is nothing to ask (DPDP section 9).
		Options.Add(UI.Small(DabdabaText::Get(TEXT("Consent.MinorNote"))));
	}
	Options.Add(UI.Toggle(DabdabaText::Get(TEXT("Consent.Crash")), bCrash, [this](bool b) { bCrash = b; Redraw(); }));
	Options.Add(UI.Small(DabdabaText::Get(TEXT("Consent.Change"))));
	if (UDabdabaPlatformSettings::Get()->HasPrivacyPolicy())
	{
		Options.Add(UI.Button(DabdabaText::Get(TEXT("Consent.ReadPolicy")), []() { FPlatformProcess::LaunchURL(*UDabdabaPlatformSettings::Get()->PrivacyPolicyUrl, nullptr, nullptr); }));
	}
	Options.Add(StatusLine(UI));
	UWidget* Choices = UI.Column(Options);
	// Refusing takes one tap, the same as accepting.
	UWidget* Buttons = UI.Row({
		FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Consent.Decline")), [this]() { Submit(false, false, false); }, EDabdabaButtonStyle::Outline, 44.f, !bSent || Pending == 0), 1.f),
		FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Consent.Save")), [this]() { Submit(bAnalytics, bCrash, bAds); }, EDabdabaButtonStyle::Primary), 1.f) });
	return UI.Box(UI.Column({
		UI.Heading(DabdabaText::Get(TEXT("Consent.Title")), 32.f),
		FDabdabaItem(UI.Row({
			FDabdabaItem(MainScroll(UI, UI.Column({ UI.Section(DabdabaText::Get(TEXT("Consent.NeededTitle"))), UI.Para(DabdabaText::Get(TEXT("Consent.Needed"))), UI.Section(DabdabaText::Get(TEXT("Consent.RightsTitle"))), UI.Para(DabdabaText::Get(TEXT("Consent.Rights"))) })), 1.f),
			FDabdabaItem(UI.Scroll(Choices), 1.f) }, 20.f), 1.f),
		Buttons }, 10.f), EDabdabaUIColour::Clear, 0.f, FMargin(24.f, 14.f));
}

UWidget* UDabdabaRoleplayCodeScreen::BuildCode(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Rules;
	for (int32 Index = 1; Index <= 5; ++Index)
	{
		Rules.Add(UI.Row({ FDabdabaItem(UI.Heading(FText::AsNumber(Index), 22.f, EDabdabaUIColour::Saffron), 0.f, HAlign_Left, VAlign_Top),
			FDabdabaItem(UI.Para(DabdabaText::Get(FString::Printf(TEXT("Code.Rule%d"), Index)), EDabdabaUIColour::Paper), 1.f, HAlign_Fill, VAlign_Center) }, 10.f));
	}
	return UI.Column(Rules, 6.f);
}

UWidget* UDabdabaRoleplayCodeScreen::Build(const FDabdabaUI& UI)
{
	return UI.Stack({ FDabdabaItem(UI.Sized(UI.Column({
		UI.Heading(DabdabaText::Get(TEXT("Code.Title")), 34.f),
		FDabdabaItem(MainScroll(UI, BuildCode(UI)), 1.f),
		UI.Button(DabdabaText::Get(TEXT("Code.Agree")), [this]()
		{
			if (UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>())
			{
				FDabdabaClientPrefs Prefs = Settings->GetPrefs();
				Prefs.bRoleplayCodeAccepted = true;
				Settings->SetPrefs(Prefs);
			}
		}, EDabdabaButtonStyle::Primary) }, 12.f), 560.f, 350.f), 0.f, HAlign_Center, VAlign_Center) });
}

UWidget* UDabdabaLoadingScreen::Build(const FDabdabaUI& UI)
{
	return UI.Stack({ FDabdabaItem(UI.Sized(UI.Column({
		UI.Heading(DabdabaText::Get(TEXT("Loading.Title")), 34.f),
		UI.Section(DabdabaText::Get(TEXT("Code.Title"))),
		UDabdabaRoleplayCodeScreen::BuildCode(UI),
		UI.Small(DabdabaText::Get(TEXT("Loading.Note"))) }, 10.f), 560.f), 0.f, HAlign_Center, VAlign_Center) });
}

TArray<int32> UDabdabaTitleScreen::GetUsedSlots() const
{
	TArray<int32> Slots;
	for (const FDabdabaCharacterSummary& Character : Characters)
	{
		Slots.Add(Character.Slot);
	}
	return Slots;
}
