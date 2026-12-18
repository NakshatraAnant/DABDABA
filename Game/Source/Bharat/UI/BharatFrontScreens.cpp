// See BharatFrontScreens.h.

#include "UI/BharatFrontScreens.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Core/BharatSettings.h"
#include "Engine/Texture2D.h"
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatServerTravelSubsystem.h"
#include "Platform/BharatConsentSubsystem.h"
#include "Platform/BharatPlatformTypes.h"
#include "Platform/BharatRemoteConfigSubsystem.h"
#include "UI/BharatClientSettings.h"
#include "UI/BharatCreatorScreen.h"
#include "UI/BharatUIManager.h"

namespace
{
	FText PendingTitleProblem;
	constexpr int32 MinimumAge = 16;

	/** The address of a city server, from remote config. Empty uses the default in the network settings. */
	FString CityAddressFor(const UBharatRemoteConfigSubsystem* Config, const FString& ServerId)
	{
		return Config ? Config->GetString(FName(*(TEXT("city_address_") + ServerId)), FString()) : FString();
	}
}

void UBharatTitleScreen::SetPendingProblem(const FText& InProblem)
{
	PendingTitleProblem = InProblem;
}

void UBharatTitleScreen::ShowProblem(const FText& InProblem)
{
	Problem = InProblem;
	Redraw();
}

void UBharatTitleScreen::OnShown()
{
	if (!PendingTitleProblem.IsEmpty())
	{
		Problem = PendingTitleProblem;
		PendingTitleProblem = FText::GetEmpty();
	}
	if (const ABharatPlayerController* Controller = GetBharatController(); Controller && Problem.IsEmpty())
	{
		Problem = Controller->GetLastKickReason();
	}
	UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>();
	if (!Backend)
	{
		return;
	}
	Backend->OnLoginStateChanged.AddUniqueDynamic(this, &UBharatTitleScreen::HandleLogin);
	Backend->OnCharactersListed.AddUniqueDynamic(this, &UBharatTitleScreen::HandleCharacters);
	if (const UBharatClientSettings* Settings = Sub<UBharatClientSettings>())
	{
		ChosenServer = Settings->GetPrefs().LastServerId;
	}
	if (Backend->GetLoginState() == EBharatLoginState::Ready)
	{
		Backend->ListCharacters();
	}
	else if (Backend->GetLoginState() == EBharatLoginState::SignedOut)
	{
		Backend->TryResumeSession();
	}
	Redraw();
}

void UBharatTitleScreen::OnClosed()
{
	if (UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>())
	{
		Backend->OnLoginStateChanged.RemoveAll(this);
		Backend->OnCharactersListed.RemoveAll(this);
	}
}

void UBharatTitleScreen::HandleLogin(EBharatLoginState NewState, const FString& Reason)
{
	if (NewState == EBharatLoginState::Ready)
	{
		Problem = FText::GetEmpty();
		if (UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>())
		{
			Backend->ListCharacters();
		}
	}
	else if (NewState == EBharatLoginState::Failed)
	{
		Problem = BharatText::Reason(Reason);
	}
	Redraw();
}

void UBharatTitleScreen::HandleCharacters(bool bOk, const TArray<FBharatCharacterSummary>& InCharacters)
{
	bCharactersKnown = bOk;
	if (bOk)
	{
		Characters = InCharacters;
	}
	else
	{
		Problem = BharatText::Get(TEXT("Title.CharactersFailed"));
	}
	Redraw();
}

const FBharatCharacterSummary* UBharatTitleScreen::CharacterOn(const FString& ServerId) const
{
	return Characters.FindByPredicate([&ServerId](const FBharatCharacterSummary& Character) { return Character.ServerId == ServerId; });
}

UWidget* UBharatTitleScreen::Build(const FBharatUI& UI)
{
	const UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>();
	const EBharatLoginState State = Backend ? Backend->GetLoginState() : EBharatLoginState::SignedOut;

	UBorder* Art = UI.Box(nullptr, EBharatUIColour::Violet, 0.f, FMargin(0.f));
	if (UTexture2D* Picture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/Art/T_TitleArt.T_TitleArt"), nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		FSlateBrush Brush;
		Brush.SetResourceObject(Picture);
		Art->SetBrush(Brush);
	}
	UWidget* Left = UI.Column({
		UI.Heading(BharatText::Get(TEXT("Title.Name")), 72.f),
		UI.Text(BharatText::Get(TEXT("Title.Tagline")), 18.f),
		UI.Row({ FBharatItem(UI.Box(UI.Text(FText::FromString(TEXT("16+")), 14.f, EBharatUIColour::Paper, true), EBharatUIColour::Clear, 0.f, FMargin(8.f, 2.f), EBharatUIColour::Paper, 2.f)),
			FBharatItem(UI.Small(BharatText::Get(TEXT("Title.Rating")), EBharatUIColour::Paper), 1.f, HAlign_Fill, VAlign_Center) }) }, 6.f);

	TArray<FBharatItem> Right;
	if (!Problem.IsEmpty())
	{
		Right.Add(UI.Marked(UI.Para(Problem, EBharatUIColour::Paper), EBharatUIColour::Siren));
	}
	Right.Add(State == EBharatLoginState::Ready ? BuildServers(UI) : BuildSignIn(UI));

	UCanvasPanel* Panel = UI.Panel();
	FBharatUI::PlaceFull(Panel, Art);
	FBharatUI::Place(Panel, Left, FVector2D(0, 0), FVector2D(0, 0), FVector2D(28, 28), FVector2D(380, 260));
	FBharatUI::Place(Panel, UI.Sized(UI.Box(UI.Column(Right), EBharatUIColour::Panel, 12.f, FMargin(14.f)), 310.f), FVector2D(1, 0), FVector2D(1, 0), FVector2D(-24, 24));
	FString Version;
	GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Version, GGameIni);
	FBharatUI::Place(Panel, UI.Small(BharatText::Format(TEXT("Title.Version"), FText::FromString(Version))), FVector2D(0, 1), FVector2D(0, 1), FVector2D(28, -14));
	return Panel;
}

UWidget* UBharatTitleScreen::BuildSignIn(const FBharatUI& UI)
{
	UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>();
	const EBharatLoginState State = Backend ? Backend->GetLoginState() : EBharatLoginState::SignedOut;
	if (State == EBharatLoginState::Authenticating || State == EBharatLoginState::Bootstrapping)
	{
		return UI.Para(BharatText::Get(TEXT("Title.SigningIn")), EBharatUIColour::Paper);
	}
	TWeakObjectPtr<UBharatBackendSubsystem> Weak = Backend;
	return UI.Column({
		UI.Section(BharatText::Get(TEXT("Title.SignIn"))),
		UI.Button(BharatText::Get(TEXT("Title.Google")), [this, Weak]() { Problem = FText::GetEmpty(); if (Weak.IsValid()) { Weak->StartGoogleLogin(); } Redraw(); }, EBharatButtonStyle::Primary),
		UI.Button(BharatText::Get(TEXT("Title.Guest")), [this, Weak]() { Problem = FText::GetEmpty(); if (Weak.IsValid()) { Weak->StartGuestLogin(); } Redraw(); }),
		UI.Small(BharatText::Get(TEXT("Title.GuestNote"))) });
}

UWidget* UBharatTitleScreen::BuildServers(const FBharatUI& UI)
{
	if (!bCharactersKnown)
	{
		return UI.Column({ UI.Para(BharatText::Get(TEXT("Common.Loading"))), UI.Button(BharatText::Get(TEXT("Common.TryAgain")), [this]()
		{
			if (UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>())
			{
				Backend->ListCharacters();
			}
		}) });
	}
	TArray<FBharatItem> Rows;
	Rows.Add(UI.Section(BharatText::Get(TEXT("Title.ChooseServer"))));
	const TArray<FBharatCityServerEntry>& Servers = UBharatSettings::Get()->CityServers;
	const bool bChosenOpen = Servers.ContainsByPredicate([this](const FBharatCityServerEntry& Entry) { return Entry.ServerId == ChosenServer && Entry.ClosedReason.IsEmpty(); });
	if (!bChosenOpen)
	{
		const FBharatCityServerEntry* First = Servers.FindByPredicate([](const FBharatCityServerEntry& Entry) { return Entry.ClosedReason.IsEmpty(); });
		ChosenServer = First ? First->ServerId : FString();
	}
	for (const FBharatCityServerEntry& Entry : Servers)
	{
		const bool bOpen = Entry.ClosedReason.IsEmpty();
		const FBharatCharacterSummary* Character = CharacterOn(Entry.ServerId);
		const FText Note = !bOpen ? Entry.ClosedReason : (Character ? BharatText::Format(TEXT("Title.CharacterLevel"), FText::FromString(Character->Name), Character->Level) : BharatText::Get(TEXT("Title.NewHere")));
		UBharatButton* Button = UI.Tappable(UI.Row({
			FBharatItem(UI.Text(Entry.DisplayName, 14.f, bOpen ? EBharatUIColour::Paper : EBharatUIColour::Muted, true), 1.f, HAlign_Left, VAlign_Center),
			FBharatItem(UI.Small(Note), 0.f, HAlign_Right, VAlign_Center) }),
			[this, Id = Entry.ServerId]() { ChosenServer = Id; Redraw(); }, Entry.ServerId == ChosenServer ? EBharatButtonStyle::Selected : EBharatButtonStyle::Row, FMargin(12.f, 11.f));
		Button->SetIsEnabled(bOpen);
		Rows.Add(Button);
	}
	if (!ChosenServer.IsEmpty())
	{
		const FBharatCharacterSummary* Character = CharacterOn(ChosenServer);
		Rows.Add(UI.Button(Character ? BharatText::Format(TEXT("Title.PlayAs"), FText::FromString(Character->Name)) : BharatText::Get(TEXT("Title.Create")), [this]() { Play(); }, EBharatButtonStyle::Primary));
	}
	else
	{
		Rows.Add(UI.Para(BharatText::Get(TEXT("Title.NoServers"))));
	}
	return UI.Column(Rows);
}

void UBharatTitleScreen::Play()
{
	UBharatUIManager* Manager = GetManager();
	if (UBharatClientSettings* Settings = Sub<UBharatClientSettings>())
	{
		FBharatClientPrefs Prefs = Settings->GetPrefs();
		Prefs.LastServerId = ChosenServer;
		Settings->SetPrefs(Prefs);
	}
	const FBharatCharacterSummary* Character = CharacterOn(ChosenServer);
	if (!Manager)
	{
		return;
	}
	if (!Character)
	{
		Manager->OpenScreen(UBharatCreatorScreen::StaticClass(), ChosenServer, 10);
		return;
	}
	if (UBharatServerTravelSubsystem* Travel = Sub<UBharatServerTravelSubsystem>())
	{
		const FString Address = CityAddressFor(Sub<UBharatRemoteConfigSubsystem>(), ChosenServer);
		const FString CharacterId = Character->CharacterId;
		// Travelling first: a refusal arrives at once and must be able to cancel it.
		Manager->SetTravelling(true);
		Travel->JoinCity(Address, CharacterId);
	}
}

bool UBharatAgeGateScreen::IsPlausibleYear(const FString& Text, int32 CurrentYear, int32& OutYear)
{
	OutYear = 0;
	if (Text.Len() != 4 || !Text.IsNumeric())
	{
		return false;
	}
	OutYear = FCString::Atoi(*Text);
	return OutYear >= CurrentYear - 120 && OutYear <= CurrentYear;
}

void UBharatAgeGateScreen::Submit()
{
	int32 Year = 0;
	if (!IsPlausibleYear(YearText, FDateTime::UtcNow().GetYear(), Year))
	{
		SetStatus(BharatText::Get(TEXT("Age.BadYear")), true);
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
	UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>();
	if (UBharatConsentSubsystem* Consent = Sub<UBharatConsentSubsystem>())
	{
		// First, because SubmitAgeGate opens the consent screen straight away.
		Consent->NoteDeclaredBirthYear(Year);
	}
	if (Backend && !Backend->SubmitAgeGate(Year))
	{
		SetStatus(BharatText::Get(TEXT("Age.BadYear")), true);
	}
}

UWidget* UBharatAgeGateScreen::Build(const FBharatUI& UI)
{
	TArray<FBharatItem> Items;
	if (bRefused)
	{
		Items.Add(UI.Heading(BharatText::Get(TEXT("Age.RefusedTitle")), 34.f));
		Items.Add(UI.Para(BharatText::Get(TEXT("Age.RefusedBody"))));
	}
	else
	{
		Items.Add(UI.Heading(BharatText::Get(TEXT("Age.Title")), 34.f));
		Items.Add(UI.Para(BharatText::Get(TEXT("Age.Body"))));
		UBharatInput* Year = UI.Input(BharatText::Get(TEXT("Age.Hint")), YearText, [this](const FString& Value) { YearText = Value.TrimStartAndEnd(); }, 4);
		Year->KeyboardType = EVirtualKeyboardType::Number;
		Items.Add(Year);
		Items.Add(StatusLine(UI));
		Items.Add(UI.Button(BharatText::Get(TEXT("Common.Continue")), [this]() { Submit(); }, EBharatButtonStyle::Primary));
	}
	return UI.Stack({ FBharatItem(UI.Sized(UI.Column(Items, 12.f), 440.f), 0.f, HAlign_Center, VAlign_Center) });
}

void UBharatConsentScreen::Submit(bool bAnalyticsOn, bool bCrashOn, bool bAdsOn)
{
	if (UBharatConsentSubsystem* Consent = Sub<UBharatConsentSubsystem>())
	{
		bSent = true;
		Consent->SetConsent(bAnalyticsOn, bCrashOn, bAdsOn);
		SetStatus(BharatText::Get(TEXT("Consent.Saving")), false);
	}
}

bool UBharatConsentScreen::CanTrack() const
{
	const UBharatConsentSubsystem* Consent = Sub<UBharatConsentSubsystem>();
	return Consent && Consent->CanOfferTracking();
}

UWidget* UBharatConsentScreen::Build(const FBharatUI& UI)
{
	TArray<FBharatItem> Options;
	if (CanTrack())
	{
		Options.Add(UI.Toggle(BharatText::Get(TEXT("Consent.Analytics")), bAnalytics, [this](bool b) { bAnalytics = b; Redraw(); }));
		Options.Add(UI.Toggle(BharatText::Get(TEXT("Consent.Ads")), bAds, [this](bool b) { bAds = b; Redraw(); }));
	}
	else
	{
		// Under 18 nothing is tracked, so there is nothing to ask (DPDP section 9).
		Options.Add(UI.Small(BharatText::Get(TEXT("Consent.MinorNote"))));
	}
	Options.Add(UI.Toggle(BharatText::Get(TEXT("Consent.Crash")), bCrash, [this](bool b) { bCrash = b; Redraw(); }));
	Options.Add(UI.Small(BharatText::Get(TEXT("Consent.Change"))));
	if (UBharatPlatformSettings::Get()->HasPrivacyPolicy())
	{
		Options.Add(UI.Button(BharatText::Get(TEXT("Consent.ReadPolicy")), []() { FPlatformProcess::LaunchURL(*UBharatPlatformSettings::Get()->PrivacyPolicyUrl, nullptr, nullptr); }));
	}
	Options.Add(StatusLine(UI));
	UWidget* Choices = UI.Column(Options);
	// Refusing takes one tap, the same as accepting.
	UWidget* Buttons = UI.Row({
		FBharatItem(UI.Button(BharatText::Get(TEXT("Consent.Decline")), [this]() { Submit(false, false, false); }, EBharatButtonStyle::Outline, 44.f, !bSent || Pending == 0), 1.f),
		FBharatItem(UI.Button(BharatText::Get(TEXT("Consent.Save")), [this]() { Submit(bAnalytics, bCrash, bAds); }, EBharatButtonStyle::Primary), 1.f) });
	return UI.Box(UI.Column({
		UI.Heading(BharatText::Get(TEXT("Consent.Title")), 32.f),
		FBharatItem(UI.Row({
			FBharatItem(MainScroll(UI, UI.Column({ UI.Section(BharatText::Get(TEXT("Consent.NeededTitle"))), UI.Para(BharatText::Get(TEXT("Consent.Needed"))), UI.Section(BharatText::Get(TEXT("Consent.RightsTitle"))), UI.Para(BharatText::Get(TEXT("Consent.Rights"))) })), 1.f),
			FBharatItem(UI.Scroll(Choices), 1.f) }, 20.f), 1.f),
		Buttons }, 10.f), EBharatUIColour::Clear, 0.f, FMargin(24.f, 14.f));
}

UWidget* UBharatRoleplayCodeScreen::BuildCode(const FBharatUI& UI)
{
	TArray<FBharatItem> Rules;
	for (int32 Index = 1; Index <= 5; ++Index)
	{
		Rules.Add(UI.Row({ FBharatItem(UI.Heading(FText::AsNumber(Index), 22.f, EBharatUIColour::Saffron), 0.f, HAlign_Left, VAlign_Top),
			FBharatItem(UI.Para(BharatText::Get(FString::Printf(TEXT("Code.Rule%d"), Index)), EBharatUIColour::Paper), 1.f, HAlign_Fill, VAlign_Center) }, 10.f));
	}
	return UI.Column(Rules, 6.f);
}

UWidget* UBharatRoleplayCodeScreen::Build(const FBharatUI& UI)
{
	return UI.Stack({ FBharatItem(UI.Sized(UI.Column({
		UI.Heading(BharatText::Get(TEXT("Code.Title")), 34.f),
		FBharatItem(MainScroll(UI, BuildCode(UI)), 1.f),
		UI.Button(BharatText::Get(TEXT("Code.Agree")), [this]()
		{
			if (UBharatClientSettings* Settings = Sub<UBharatClientSettings>())
			{
				FBharatClientPrefs Prefs = Settings->GetPrefs();
				Prefs.bRoleplayCodeAccepted = true;
				Settings->SetPrefs(Prefs);
			}
		}, EBharatButtonStyle::Primary) }, 12.f), 560.f, 350.f), 0.f, HAlign_Center, VAlign_Center) });
}

UWidget* UBharatLoadingScreen::Build(const FBharatUI& UI)
{
	return UI.Stack({ FBharatItem(UI.Sized(UI.Column({
		UI.Heading(BharatText::Get(TEXT("Loading.Title")), 34.f),
		UI.Section(BharatText::Get(TEXT("Code.Title"))),
		UBharatRoleplayCodeScreen::BuildCode(UI),
		UI.Small(BharatText::Get(TEXT("Loading.Note"))) }, 10.f), 560.f), 0.f, HAlign_Center, VAlign_Center) });
}

TArray<int32> UBharatTitleScreen::GetUsedSlots() const
{
	TArray<int32> Slots;
	for (const FBharatCharacterSummary& Character : Characters)
	{
		Slots.Add(Character.Slot);
	}
	return Slots;
}
