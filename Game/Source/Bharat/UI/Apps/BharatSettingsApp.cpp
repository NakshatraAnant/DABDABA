// See BharatSettingsApp.h.

#include "UI/Apps/BharatSettingsApp.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatBackendSubsystem.h"
#include "Combat/BharatCombatPreferences.h"
#include "Dom/JsonObject.h"
#include "Engine/LocalPlayer.h"
#include "HAL/PlatformProcess.h"
#include "LiveOps/BharatStoreSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "Phone/BharatPhoneComponent.h"
#include "Platform/BharatConsentSubsystem.h"
#include "Platform/BharatGraphicsTierSubsystem.h"
#include "Platform/BharatPlatformTypes.h"
#include "Platform/BharatPushSubsystem.h"
#include "Social/BharatChatSubsystem.h"
#include "Social/BharatSafetySubsystem.h"
#include "Social/BharatVoiceSubsystem.h"
#include "UI/BharatHud.h"
#include "UI/BharatSafetyScreens.h"
#include "UI/BharatUIManager.h"

namespace
{
	constexpr int32 SettingsDialogZ = 60;

	UBharatCombatPreferences* CombatPrefs(const UUserWidget& Widget)
	{
		const ULocalPlayer* Player = Widget.GetOwningLocalPlayer();
		return Player ? Player->GetSubsystem<UBharatCombatPreferences>() : nullptr;
	}

	FText TierLabel(EBharatGraphicsTier Tier)
	{
		return BharatText::Get(TEXT("Settings.Tier.") + StaticEnum<EBharatGraphicsTier>()->GetNameStringByValue(static_cast<int64>(Tier)));
	}
}

const TCHAR* UBharatSettingsApp::PageId(EBharatSettingsPage InPage)
{
	switch (InPage)
	{
	case EBharatSettingsPage::Picture: return TEXT("Picture");
	case EBharatSettingsPage::Controls: return TEXT("Controls");
	case EBharatSettingsPage::Access: return TEXT("Access");
	case EBharatSettingsPage::Voice: return TEXT("Voice");
	case EBharatSettingsPage::Privacy: return TEXT("Privacy");
	case EBharatSettingsPage::Limits: return TEXT("Limits");
	case EBharatSettingsPage::Account: return TEXT("Account");
	default: return TEXT("Credits");
	}
}

bool UBharatSettingsApp::IsPin(const FString& Text)
{
	if (Text.Len() < 4 || Text.Len() > 6)
	{
		return false;
	}
	for (const TCHAR Each : Text)
	{
		if (Each < TEXT('0') || Each > TEXT('9'))
		{
			return false;
		}
	}
	return true;
}

void UBharatSettingsApp::SwapControls(FBharatClientPrefs& Prefs, bool bVehicle, FName Place, FName NewAction)
{
	const TArray<FBharatHudControl>& Defaults = FBharatHudControl::Defaults(bVehicle);
	auto ActionIn = [&Prefs](FName Each)
	{
		const FName* Swapped = Prefs.ControlSwaps.Find(Each);
		return Swapped ? *Swapped : Each;
	};
	const FName Old = ActionIn(Place);
	if (Old == NewAction)
	{
		return;
	}
	for (const FBharatHudControl& Control : Defaults)
	{
		if (ActionIn(Control.Id) == NewAction)
		{
			Prefs.ControlSwaps.Add(Control.Id, Old);
			Prefs.ControlSwaps.Add(Place, NewAction);
			return;
		}
	}
}

void UBharatSettingsApp::OnShown()
{
	if (UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>())
	{
		Safety->OnListsChanged.AddUniqueDynamic(this, &UBharatSettingsApp::HandleChanged);
	}
	if (UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>())
	{
		Backend->RefreshProfile();
	}
}

void UBharatSettingsApp::HandleChanged()
{
	Redraw();
}

const FBharatClientPrefs& UBharatSettingsApp::GetPrefs() const
{
	static const FBharatClientPrefs Fallback;
	const UBharatClientSettings* Settings = Sub<UBharatClientSettings>();
	return Settings ? Settings->GetPrefs() : Fallback;
}

void UBharatSettingsApp::ChangePrefs(TFunctionRef<void(FBharatClientPrefs&)> Change)
{
	if (UBharatClientSettings* Settings = Sub<UBharatClientSettings>())
	{
		FBharatClientPrefs Prefs = Settings->GetPrefs();
		Change(Prefs);
		Settings->SetPrefs(Prefs);
	}
	Redraw();
}

UWidget* UBharatSettingsApp::PrefToggle(const FBharatUI& UI, const TCHAR* Key, bool FBharatClientPrefs::* Field)
{
	return UI.Toggle(BharatText::Get(Key), GetPrefs().*Field, [this, Field](bool bOn) { ChangePrefs([Field, bOn](FBharatClientPrefs& Prefs) { Prefs.*Field = bOn; }); });
}

UWidget* UBharatSettingsApp::BuildApp(const FBharatUI& UI)
{
	TArray<FBharatItem> Pages;
	for (const EBharatSettingsPage Each : { EBharatSettingsPage::Picture, EBharatSettingsPage::Controls, EBharatSettingsPage::Access, EBharatSettingsPage::Voice, EBharatSettingsPage::Privacy, EBharatSettingsPage::Limits, EBharatSettingsPage::Account, EBharatSettingsPage::Credits })
	{
		Pages.Add(UI.Button(BharatText::Get(FString(TEXT("Settings.Page.")) + PageId(Each)), [this, Each]() { Page = Each; Redraw(); }, Each == Page ? EBharatButtonStyle::Selected : EBharatButtonStyle::Row));
	}
	UWidget* Body = nullptr;
	switch (Page)
	{
	case EBharatSettingsPage::Picture: Body = BuildPicture(UI); break;
	case EBharatSettingsPage::Controls: Body = BuildControls(UI); break;
	case EBharatSettingsPage::Access: Body = BuildAccess(UI); break;
	case EBharatSettingsPage::Voice: Body = BuildVoice(UI); break;
	case EBharatSettingsPage::Privacy: Body = BuildPrivacy(UI); break;
	case EBharatSettingsPage::Limits: Body = BuildLimits(UI); break;
	case EBharatSettingsPage::Account: Body = BuildAccount(UI); break;
	default: Body = BuildCredits(UI); break;
	}
	return UI.Row({ FBharatItem(UI.Sized(UI.Scroll(UI.Column(Pages, 6.f)), 170.f)), FBharatItem(MainScroll(UI, Body), 1.f) }, 18.f);
}

UWidget* UBharatSettingsApp::BuildPicture(const FBharatUI& UI)
{
	const UBharatGraphicsTierSubsystem* Graphics = Sub<UBharatGraphicsTierSubsystem>();
	if (!Graphics)
	{
		return UI.Space(1.f);
	}
	const bool bManual = Graphics->IsManualTier();
	return UI.Column({
		UI.Choice(BharatText::Get(TEXT("Settings.Tier")), { BharatText::Format(TEXT("Settings.TierAuto"), TierLabel(Graphics->GetAutomaticTier())), TierLabel(EBharatGraphicsTier::Standard), TierLabel(EBharatGraphicsTier::High), TierLabel(EBharatGraphicsTier::Ultra) },
			bManual ? static_cast<int32>(Graphics->GetTier()) + 1 : 0, [this](int32 Pick)
			{
				if (UBharatGraphicsTierSubsystem* Each = Sub<UBharatGraphicsTierSubsystem>())
				{
					Each->SetManualTier(Pick == 0, static_cast<EBharatGraphicsTier>(FMath::Max(0, Pick - 1)));
				}
				Redraw();
			}),
		UI.Small(BharatText::Get(TEXT("Settings.TierHelp"))),
		UI.Toggle(BharatText::Get(TEXT("Settings.BatterySaver")), Graphics->IsBatterySaver(), [this](bool bOn) { if (UBharatGraphicsTierSubsystem* Each = Sub<UBharatGraphicsTierSubsystem>()) { Each->SetBatterySaver(bOn); } Redraw(); }),
		Graphics->Can60Fps() ? UI.Toggle(BharatText::Get(TEXT("Settings.Fps60")), Graphics->Wants60Fps(), [this](bool bOn) { if (UBharatGraphicsTierSubsystem* Each = Sub<UBharatGraphicsTierSubsystem>()) { Each->SetWants60Fps(bOn); } Redraw(); }) : nullptr,
		UI.Button(BharatText::Get(TEXT("Settings.Benchmark")), [this]()
		{
			if (UBharatGraphicsTierSubsystem* Each = Sub<UBharatGraphicsTierSubsystem>())
			{
				Each->RunBenchmark();
				Close();
			}
		}, EBharatButtonStyle::Outline, 44.f, !Graphics->IsBenchmarkRunning()) });
}

UWidget* UBharatSettingsApp::BuildControls(const FBharatUI& UI)
{
	const FBharatClientPrefs& Prefs = GetPrefs();
	TArray<FBharatItem> Rows = {
		UI.Slider(BharatText::Get(TEXT("Settings.ControlSize")), Prefs.ControlScale, 0.8f, 1.4f, [this](float Value) { ChangePrefs([Value](FBharatClientPrefs& Each) { Each.ControlScale = Value; }); }),
		PrefToggle(UI, TEXT("Settings.LeftHanded"), &FBharatClientPrefs::bLeftHanded),
		PrefToggle(UI, TEXT("Settings.OneThumb"), &FBharatClientPrefs::bOneThumbDriving),
		PrefToggle(UI, TEXT("Settings.Haptics"), &FBharatClientPrefs::bHaptics) };
	if (const UBharatCombatPreferences* Combat = CombatPrefs(*this))
	{
		const FBharatCombatPrefs Now = Combat->GetPrefs();
		auto Change = [this](TFunction<void(FBharatCombatPrefs&)> Edit)
		{
			if (UBharatCombatPreferences* Each = CombatPrefs(*this))
			{
				FBharatCombatPrefs Next = Each->GetPrefs();
				Edit(Next);
				Each->SetPrefs(Next);
			}
			Redraw();
		};
		Rows.Add(UI.Slider(BharatText::Get(TEXT("Settings.Look")), Now.LookSensitivity, 0.2f, 3.f, [Change](float Value) { Change([Value](FBharatCombatPrefs& Each) { Each.LookSensitivity = Value; }); }));
		Rows.Add(UI.Slider(BharatText::Get(TEXT("Settings.AimAssist")), Now.AimAssistStrength, 0.f, 1.f, [Change](float Value) { Change([Value](FBharatCombatPrefs& Each) { Each.AimAssistStrength = Value; }); }));
		Rows.Add(UI.Toggle(BharatText::Get(TEXT("Settings.AutoFire")), Now.bAutoFire, [Change](bool bOn) { Change([bOn](FBharatCombatPrefs& Each) { Each.bAutoFire = bOn; }); }));
		Rows.Add(UI.Toggle(BharatText::Get(TEXT("Settings.CoverSnap")), Now.bCoverSnap, [Change](bool bOn) { Change([bOn](FBharatCombatPrefs& Each) { Each.bCoverSnap = bOn; }); }));
		Rows.Add(UI.Toggle(BharatText::Get(TEXT("Settings.Gyro")), Now.bGyroAim, [Change](bool bOn) { Change([bOn](FBharatCombatPrefs& Each) { Each.bGyroAim = bOn; }); }));
		if (Now.bGyroAim)
		{
			Rows.Add(UI.Slider(BharatText::Get(TEXT("Settings.GyroSpeed")), Now.GyroSensitivity, 0.2f, 3.f, [Change](float Value) { Change([Value](FBharatCombatPrefs& Each) { Each.GyroSensitivity = Value; }); }));
		}
	}
	Rows.Add(UI.Choice(BharatText::Get(TEXT("Settings.ControlSet")), { BharatText::Get(TEXT("Settings.OnFoot")), BharatText::Get(TEXT("Settings.Riding")) }, bVehicleControls ? 1 : 0, [this](int32 Pick) { bVehicleControls = Pick == 1; PickedSlot = NAME_None; Redraw(); }));
	// Remapping: pick a place on the screen, then what that place should do.
	Rows.Add(UI.Small(BharatText::Get(TEXT("Settings.RemapHelp"))));
	TArray<UWidget*> Slots;
	for (const FBharatHudControl& Control : FBharatHudControl::Defaults(bVehicleControls))
	{
		const FName Place = Control.Id;
		const FName* Swapped = Prefs.ControlSwaps.Find(Place);
		const FText Action = BharatText::Get(TEXT("Hud.Control.") + (Swapped ? *Swapped : Place).ToString());
		Slots.Add(UI.Button(Action, [this, Place]()
		{
			if (PickedSlot.IsNone())
			{
				PickedSlot = Place;
			}
			else
			{
				const FName From = PickedSlot;
				PickedSlot = NAME_None;
				const bool bVehicle = bVehicleControls;
				ChangePrefs([From, Place, bVehicle](FBharatClientPrefs& Each)
				{
					const FName* Other = Each.ControlSwaps.Find(Place);
					SwapControls(Each, bVehicle, From, Other ? *Other : Place);
				});
			}
			Redraw();
		}, Place == PickedSlot ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline));
	}
	Rows.Add(UI.Wrap(Slots, 6.f));
	Rows.Add(UI.Row({
		UI.Button(BharatText::Get(TEXT("Settings.MoveButtons")), [this]() { if (UBharatUIManager* Manager = GetManager()) { Manager->OpenScreen(UBharatLayoutScreen::StaticClass(), bVehicleControls ? TEXT("vehicle") : TEXT("foot"), SettingsDialogZ); } }, EBharatButtonStyle::Primary),
		UI.Button(BharatText::Get(TEXT("Settings.ResetControls")), [this]() { ChangePrefs([](FBharatClientPrefs& Each) { Each.ControlOffsets.Reset(); Each.ControlSwaps.Reset(); Each.ControlScale = 1.f; Each.bLeftHanded = false; }); }) }));
	return UI.Column(Rows);
}

UWidget* UBharatSettingsApp::BuildAccess(const FBharatUI& UI)
{
	const FBharatClientPrefs& Prefs = GetPrefs();
	TArray<FText> Languages;
	for (const FString& Each : BharatText::Languages())
	{
		Languages.Add(BharatText::Get(TEXT("Settings.Language.") + Each));
	}
	return UI.Column({
		UI.Choice(BharatText::Get(TEXT("Settings.Language")), Languages, FMath::Max(0, BharatText::Languages().IndexOfByKey(Prefs.Language)), [this](int32 Pick) { ChangePrefs([Pick](FBharatClientPrefs& Each) { Each.Language = BharatText::Languages()[Pick]; }); }),
		UI.Choice(BharatText::Get(TEXT("Settings.TextSize")), { BharatText::Get(TEXT("Settings.Text.Normal")), BharatText::Get(TEXT("Settings.Text.Large")), BharatText::Get(TEXT("Settings.Text.Largest")) }, Prefs.TextScaleStep, [this](int32 Pick) { ChangePrefs([Pick](FBharatClientPrefs& Each) { Each.TextScaleStep = Pick; }); }),
		UI.Choice(BharatText::Get(TEXT("Settings.ColourBlind")), { BharatText::Get(TEXT("Common.Off")), BharatText::Get(TEXT("Settings.Protanopia")), BharatText::Get(TEXT("Settings.Deuteranopia")), BharatText::Get(TEXT("Settings.Tritanopia")) }, static_cast<int32>(Prefs.ColourBlind), [this](int32 Pick) { ChangePrefs([Pick](FBharatClientPrefs& Each) { Each.ColourBlind = static_cast<EBharatColourBlindMode>(Pick); }); }),
		PrefToggle(UI, TEXT("Settings.Subtitles"), &FBharatClientPrefs::bSubtitles),
		PrefToggle(UI, TEXT("Settings.SpeakerNames"), &FBharatClientPrefs::bSpeakerNames),
		PrefToggle(UI, TEXT("Settings.SoundCues"), &FBharatClientPrefs::bVisualSoundCues),
		PrefToggle(UI, TEXT("Settings.QuickPhrases"), &FBharatClientPrefs::bQuickPhrases),
		PrefToggle(UI, TEXT("Settings.Immersive"), &FBharatClientPrefs::bImmersive),
		UI.Slider(BharatText::Get(TEXT("Settings.ScreenShake")), Prefs.ScreenShake, 0.f, 1.f, [this](float Value) { ChangePrefs([Value](FBharatClientPrefs& Each) { Each.ScreenShake = Value; }); }) });
}

UWidget* UBharatSettingsApp::BuildVoice(const FBharatUI& UI)
{
	const UBharatVoiceSubsystem* Voice = Sub<UBharatVoiceSubsystem>();
	const EBharatVoiceStatus VoiceStatus = Voice ? Voice->GetStatus() : EBharatVoiceStatus::NotConnected;
	const bool bReady = VoiceStatus == EBharatVoiceStatus::Available;
	// D-223: voice stays off until an adult is verified and a server is connected, and the reason is always said here.
	TArray<FBharatItem> Rows = { UI.Marked(UI.Row({ FBharatItem(UI.Icon(bReady ? EBharatShape::Mic : EBharatShape::MicOff, bReady ? EBharatUIColour::Teal : EBharatUIColour::Saffron, 22.f), 0.f, HAlign_Center, VAlign_Center),
		FBharatItem(UI.Para(BharatText::Get(UBharatVoiceSubsystem::GetStatusKey(VoiceStatus)), EBharatUIColour::Paper, 15.f), 1.f) }), bReady ? EBharatUIColour::Teal : EBharatUIColour::Saffron),
		UI.Small(BharatText::Get(TEXT("Settings.VoiceRule"))) };
	if (Voice && VoiceStatus != EBharatVoiceStatus::NeedsAgeCheck)
	{
		Rows.Add(UI.Toggle(BharatText::Get(TEXT("Settings.VoiceOn")), Voice->IsEnabled(), [this](bool bOn) { if (UBharatVoiceSubsystem* Each = Sub<UBharatVoiceSubsystem>()) { Each->SetEnabled(bOn); } Redraw(); }));
		Rows.Add(UI.Toggle(BharatText::Get(TEXT("Settings.PushToTalk")), Voice->IsPushToTalk(), [this](bool bOn) { if (UBharatVoiceSubsystem* Each = Sub<UBharatVoiceSubsystem>()) { Each->SetPushToTalk(bOn); } Redraw(); }));
		Rows.Add(UI.Slider(BharatText::Get(TEXT("Settings.VoiceVolume")), Voice->GetVolume(), 0.f, 1.f, [this](float Value) { if (UBharatVoiceSubsystem* Each = Sub<UBharatVoiceSubsystem>()) { Each->SetVolume(Value); } }));
	}
	Rows.Add(UI.Toggle(BharatText::Get(TEXT("Settings.MaskWords")), GetPrefs().bMaskProfanity, [this](bool bOn)
	{
		ChangePrefs([bOn](FBharatClientPrefs& Each) { Each.bMaskProfanity = bOn; });
		if (UBharatChatSubsystem* Chat = Sub<UBharatChatSubsystem>())
		{
			Chat->SetMaskProfanity(bOn);
		}
	}));
	if (const UBharatSafetySubsystem* Safety = Sub<UBharatSafetySubsystem>())
	{
		Rows.Add(UI.Section(BharatText::Format(TEXT("Settings.Blocked"), Safety->GetBlockedUsers().Num())));
		const UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer());
		for (const FString& Id : Safety->GetBlockedUsers())
		{
			// A blocked player who was never a contact has only an id here; names are not kept after a block.
			const FBharatPhoneContact* Known = Phone ? Phone->GetContacts().FindByPredicate([&Id](const FBharatPhoneContact& Each) { return Each.UserId == Id; }) : nullptr;
			Rows.Add(UI.Row({ FBharatItem(UI.Text(Known ? FText::FromString(Known->Name) : BharatText::Format(TEXT("Settings.BlockedPlayer"), FText::FromString(Id.Right(6)))), 1.f, HAlign_Fill, VAlign_Center),
				UI.Button(BharatText::Get(TEXT("Settings.Unblock")), [this, Id]() { if (UBharatSafetySubsystem* Each = Sub<UBharatSafetySubsystem>()) { Each->SetBlocked(Id, false); } Redraw(); }) }));
		}
	}
	return UI.Column(Rows);
}

UWidget* UBharatSettingsApp::BuildPrivacy(const FBharatUI& UI)
{
	TArray<FBharatItem> Rows = { UI.Para(BharatText::Get(TEXT("Consent.Rights"))) };
	const UBharatConsentSubsystem* Consent = Sub<UBharatConsentSubsystem>();
	if (Consent)
	{
		const FBharatConsentState Now = Consent->GetConsent();
		auto Set = [this](TFunction<void(FBharatConsentState&)> Edit)
		{
			if (UBharatConsentSubsystem* Each = Sub<UBharatConsentSubsystem>())
			{
				FBharatConsentState Next = Each->GetConsent();
				Edit(Next);
				Each->SetConsent(Next.bAnalytics, Next.bCrashReports, Next.bPersonalisedAds);
			}
			Redraw();
		};
		Rows.Add(UI.Toggle(BharatText::Get(TEXT("Consent.Crash")), Now.bCrashReports, [Set](bool bOn) { Set([bOn](FBharatConsentState& Each) { Each.bCrashReports = bOn; }); }));
		if (Consent->CanOfferTracking())
		{
			Rows.Add(UI.Toggle(BharatText::Get(TEXT("Consent.Analytics")), Now.bAnalytics, [Set](bool bOn) { Set([bOn](FBharatConsentState& Each) { Each.bAnalytics = bOn; }); }));
			Rows.Add(UI.Toggle(BharatText::Get(TEXT("Consent.Ads")), Now.bPersonalisedAds, [Set](bool bOn) { Set([bOn](FBharatConsentState& Each) { Each.bPersonalisedAds = bOn; }); }));
		}
		else
		{
			Rows.Add(UI.Small(BharatText::Get(TEXT("Consent.MinorNote"))));
		}
	}
	if (UBharatPlatformSettings::Get()->HasPrivacyPolicy())
	{
		Rows.Add(UI.Button(BharatText::Get(TEXT("Consent.ReadPolicy")), []() { FPlatformProcess::LaunchURL(*UBharatPlatformSettings::Get()->PrivacyPolicyUrl, nullptr, nullptr); }));
	}
	if (const UBharatPushSubsystem* Push = Sub<UBharatPushSubsystem>())
	{
		Rows.Add(UI.Section(BharatText::Get(TEXT("Settings.Push"))));
		Rows.Add(UI.Toggle(BharatText::Get(TEXT("Settings.PushOn")), Push->IsPushEnabled(), [this](bool bOn) { if (UBharatPushSubsystem* Each = Sub<UBharatPushSubsystem>()) { Each->MarkOptInOffered(); Each->SetPushEnabled(bOn); } Redraw(); }));
		for (const FString& Topic : UBharatPushSubsystem::KnownTopics())
		{
			Rows.Add(UI.Toggle(BharatText::Get(TEXT("Settings.Topic.") + Topic), Push->IsTopicOn(Topic), [this, Topic](bool bOn) { if (UBharatPushSubsystem* Each = Sub<UBharatPushSubsystem>()) { Each->SetTopic(Topic, bOn); } Redraw(); }, Push->IsPushEnabled()));
		}
	}
	return UI.Column(Rows);
}

UWidget* UBharatSettingsApp::BuildLimits(const FBharatUI& UI)
{
	const UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>();
	if (!Backend)
	{
		return UI.Space(1.f);
	}
	const FBharatAccountProfile& Profile = Backend->GetProfile();
	if (LimitMinutes < 0)
	{
		LimitMinutes = static_cast<int32>(Profile.DailyLimitSeconds / 60);
	}
	const int32 Options[] = { 0, 60, 120, 180, 240 };
	TArray<FText> Labels;
	int32 Chosen = 0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Options); ++Index)
	{
		Labels.Add(Options[Index] == 0 ? BharatText::Get(TEXT("Settings.NoLimit")) : BharatText::Format(TEXT("Settings.Hours"), Options[Index] / 60));
		Chosen = Options[Index] == LimitMinutes ? Index : Chosen;
	}
	return UI.Column({
		UI.Para(BharatText::Format(TEXT("Settings.PlayedToday"), Profile.PlaytimeTodaySeconds / 3600, Profile.PlaytimeTodaySeconds % 3600 / 60), EBharatUIColour::Paper),
		UI.Choice(BharatText::Get(TEXT("Settings.DailyLimit")), Labels, Chosen, [this](int32 Pick) { const int32 Minutes[] = { 0, 60, 120, 180, 240 }; LimitMinutes = Minutes[Pick]; Redraw(); }),
		UI.Para(BharatText::Get(TEXT("Settings.PinHelp"))),
		UI.Input(BharatText::Get(TEXT("Settings.Pin")), Pin, [this](const FString& Text) { Pin = Text; }, 6, true),
		UI.Button(BharatText::Get(TEXT("Settings.SaveLimit")), [this]()
		{
			if (!Pin.IsEmpty() && !IsPin(Pin))
			{
				SetStatus(BharatText::Get(TEXT("Settings.BadPin")), true);
				return;
			}
			const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
			Payload->SetNumberField(TEXT("daily_limit_minutes"), LimitMinutes);
			if (!Pin.IsEmpty())
			{
				Payload->SetStringField(TEXT("parental_pin"), Pin);
			}
			Pin.Reset();
			CallRpc(TEXT("account_set_limits"), Payload, [this](const FJsonObject&)
			{
				SetStatus(BharatText::Get(TEXT("Settings.LimitSaved")), false);
				if (UBharatBackendSubsystem* Each = Sub<UBharatBackendSubsystem>())
				{
					Each->RefreshProfile();
				}
				Redraw();
			});
		}, EBharatButtonStyle::Primary, 44.f, Pending == 0) });
}

UWidget* UBharatSettingsApp::BuildAccount(const FBharatUI& UI)
{
	const ABharatPlayerState* State = GetBharatPlayerState();
	TArray<FBharatItem> Rows;
	if (State && State->GetProfile().bIsModerator)
	{
		Rows.Add(UI.Button(BharatText::Get(TEXT("App.Moderation.Title")), [this]() { if (UBharatUIManager* Manager = GetManager()) { Manager->OpenScreen(UBharatModerationScreen::StaticClass(), FString(), SettingsDialogZ); } }, EBharatButtonStyle::Primary));
	}
	const UBharatStoreSubsystem* Store = Sub<UBharatStoreSubsystem>();
	TArray<UWidget*> Papers = { UI.Button(BharatText::Get(TEXT("Settings.WallpaperPlain")), [this]() { if (UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer())) { Phone->SetWallpaper(NAME_None); } Redraw(); }) };
	if (Store)
	{
		for (const FBharatStoreOffer& Offer : Store->GetCosmetics())
		{
			if (Offer.Kind == TEXT("phone_wallpaper") && Offer.bOwned)
			{
				const FName Id(*Offer.Id);
				Papers.Add(UI.Button(FText::FromString(Offer.DisplayName), [this, Id]() { if (UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(GetOwningPlayer())) { Phone->SetWallpaper(Id); } Redraw(); }));
			}
		}
	}
	Rows.Add(UI.Section(BharatText::Get(TEXT("Settings.Wallpaper"))));
	Rows.Add(UI.Wrap(Papers, 6.f));
	Rows.Add(UI.Section(BharatText::Get(TEXT("Settings.YourData"))));
	Rows.Add(UI.Para(BharatText::Get(TEXT("Settings.DataHelp"))));
	Rows.Add(UI.Button(BharatText::Get(TEXT("Settings.Export")), [this]()
	{
		CallRpc(TEXT("account_export_data"), MakeShared<FJsonObject>(), [this](const FJsonObject& Reply)
		{
			const FString File = FPaths::ProjectSavedDir() / TEXT("MyData.json");
			const bool bOk = FFileHelper::SaveStringToFile(BharatBackendJson::Write(MakeShared<FJsonObject>(Reply)), *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			SetStatus(bOk ? BharatText::Format(TEXT("Settings.Exported"), FText::FromString(FPaths::ConvertRelativePathToFull(File))) : BharatText::Get(TEXT("Settings.ExportFailed")), !bOk);
			Redraw();
		});
	}, EBharatButtonStyle::Outline, 44.f, Pending == 0));
	Rows.Add(UI.Row({
		UI.Button(BharatText::Get(TEXT("Settings.Delete")), [this]()
		{
			Confirm(BharatText::Get(TEXT("Settings.Delete")), BharatText::Get(TEXT("Settings.DeleteBody")), BharatText::Get(TEXT("Settings.DeleteYes")), [this]()
			{
				const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
				Payload->SetBoolField(TEXT("confirm"), true);
				CallRpc(TEXT("account_delete_request"), Payload, [this](const FJsonObject&) { SetStatus(BharatText::Get(TEXT("Settings.DeleteAsked")), false); Redraw(); });
			});
		}, EBharatButtonStyle::Danger, 44.f, Pending == 0),
		UI.Button(BharatText::Get(TEXT("Settings.DeleteCancel")), [this]() { CallRpc(TEXT("account_delete_cancel"), MakeShared<FJsonObject>(), [this](const FJsonObject&) { SetStatus(BharatText::Get(TEXT("Settings.DeleteCancelled")), false); Redraw(); }); }, EBharatButtonStyle::Outline, 44.f, Pending == 0) }));
	if (State && !State->GetCharacterId().IsEmpty())
	{
		const FString Name = State->GetPublicName().ToString();
		Rows.Add(UI.Section(BharatText::Get(TEXT("Settings.Retire")), EBharatUIColour::Siren));
		Rows.Add(UI.Para(BharatText::Format(TEXT("Settings.RetireHelp"), FText::FromString(Name))));
		Rows.Add(UI.Input(BharatText::Get(TEXT("Settings.RetireHint")), RetireText, [this](const FString& Text) { RetireText = Text; }, 40));
		Rows.Add(UI.Button(BharatText::Get(TEXT("Settings.RetireYes")), [this]()
		{
			const ABharatPlayerState* Me = GetBharatPlayerState();
			UBharatBackendSubsystem* Backend = Sub<UBharatBackendSubsystem>();
			const FString MyName = Me ? Me->GetPublicName().ToString() : FString();
			if (!Backend || RetireText.TrimStartAndEnd() != MyName)
			{
				SetStatus(BharatText::Reason(TEXT("confirm_required")), true);
				return;
			}
			Confirm(BharatText::Get(TEXT("Settings.Retire")), BharatText::Get(TEXT("Settings.RetireBody")), BharatText::Get(TEXT("Settings.RetireYes")), [this, MyName]()
			{
				const ABharatPlayerState* Each = GetBharatPlayerState();
				UBharatBackendSubsystem* Server = Sub<UBharatBackendSubsystem>();
				if (Each && Server)
				{
					FBharatRpcCompleteDynamic Done;
					Done.BindDynamic(this, &UBharatSettingsApp::HandleRetired);
					Server->RequestPermanentDeath(Each->GetCharacterId(), MyName, RetireText.TrimStartAndEnd(), Done);
				}
			});
		}, EBharatButtonStyle::Danger));
	}
	Rows.Add(UI.Button(BharatText::Get(TEXT("Settings.SignOut")), [this]()
	{
		Confirm(BharatText::Get(TEXT("Settings.SignOut")), BharatText::Get(TEXT("Settings.SignOutBody")), BharatText::Get(TEXT("Settings.SignOut")), [this]()
		{
			if (UBharatBackendSubsystem* Each = Sub<UBharatBackendSubsystem>())
			{
				Each->SignOut();
			}
		});
	}));
	return UI.Column(Rows);
}

void UBharatSettingsApp::HandleRetired(const FBharatRpcResultBP& Result)
{
	SetStatus(Result.bOk ? BharatText::Get(TEXT("Settings.Retired")) : BharatText::Reason(Result.Reason), !Result.bOk);
	Redraw();
}

UWidget* UBharatSettingsApp::BuildCredits(const FBharatUI& UI)
{
	return UI.Column({
		UI.Heading(BharatText::Get(TEXT("Title.Name")), 30.f),
		UI.Para(BharatText::Get(TEXT("Credits.Fiction"))),
		UI.Section(BharatText::Get(TEXT("Credits.Map"))),
		// The licence asks for this credit; it is also on every map view.
		UI.Text(BharatText::MapCredit(), 15.f, EBharatUIColour::Paper, true),
		UI.Para(BharatText::Get(TEXT("Credits.MapBody"))),
		UI.Button(BharatText::Get(TEXT("Credits.OpenLicence")), []() { FPlatformProcess::LaunchURL(TEXT("https://www.openstreetmap.org/copyright"), nullptr, nullptr); }),
		UI.Section(BharatText::Get(TEXT("Credits.Elevation"))),
		UI.Para(BharatText::Get(TEXT("Credits.ElevationBody"))),
		UI.Section(BharatText::Get(TEXT("Credits.Fonts"))),
		UI.Para(BharatText::Get(TEXT("Credits.FontsBody"))),
		UI.Section(BharatText::Get(TEXT("Credits.Engine"))),
		UI.Para(BharatText::Get(TEXT("Credits.EngineBody"))) });
}

UWidget* UBharatLayoutScreen::Build(const FBharatUI& UI)
{
	if (!bLoaded)
	{
		const UBharatClientSettings* Settings = Sub<UBharatClientSettings>();
		Draft = Settings ? Settings->GetPrefs() : FBharatClientPrefs();
		bLoaded = true;
	}
	Canvas = UI.Canvas(FVector2D(844.0, 390.0), [this](FBharatPainter& P)
	{
		const FVector2f Size = P.Size();
		const TArray<FBharatHudControl> Controls = FBharatHudControl::Layout(IsVehicle(), Draft);
		for (int32 Index = 0; Index < Controls.Num(); ++Index)
		{
			const FVector2f Centre = Size * FVector2f(Controls[Index].Anchor) + FVector2f(Controls[Index].Centre);
			P.Circle(Centre, Controls[Index].Size * 0.5f, UBharatUIStyle::Colour(Index == Held ? EBharatUIColour::Saffron : EBharatUIColour::Card));
			P.NextLayer();
			P.Ring(Centre, Controls[Index].Size * 0.5f, UBharatUIStyle::Colour(EBharatUIColour::Paper), 2.f);
			P.Text(BharatText::Get(TEXT("Hud.Control.") + Controls[Index].Id.ToString()), Centre, UBharatUIStyle::Body(12.f, true), UBharatUIStyle::Colour(Index == Held ? EBharatUIColour::Ink : EBharatUIColour::Paper), true);
		}
	});
	Canvas->SetVisibility(ESlateVisibility::Visible);
	Canvas->OnPointer = [this](EBharatPointerPhase Phase, const FVector2f& Local, const FVector2f& Size)
	{
		const TArray<FBharatHudControl> Controls = FBharatHudControl::Layout(IsVehicle(), Draft);
		if (Phase == EBharatPointerPhase::Down)
		{
			Held = INDEX_NONE;
			for (int32 Index = 0; Index < Controls.Num(); ++Index)
			{
				const FVector2f Centre = Size * FVector2f(Controls[Index].Anchor) + FVector2f(Controls[Index].Centre);
				if ((Local - Centre).Size() <= Controls[Index].Size * 0.5f)
				{
					Held = Index;
				}
			}
		}
		else if (Phase == EBharatPointerPhase::Move && Held != INDEX_NONE)
		{
			// Offsets belong to the place, not to the action now in it, and are stored before mirroring.
			const FName Place = FBharatHudControl::Defaults(IsVehicle())[Held].Id;
			const FVector2D Step((Local.X - LastAt.X) * (Draft.bLeftHanded ? -1.f : 1.f), Local.Y - LastAt.Y);
			Draft.ControlOffsets.FindOrAdd(Place) += Step;
			Draft = UBharatClientSettings::Sanitize(Draft);
		}
		else if (Phase == EBharatPointerPhase::Up)
		{
			Held = INDEX_NONE;
		}
		LastAt = Local;
		if (Canvas)
		{
			Canvas->Repaint();
		}
		return true;
	};
	UCanvasPanel* Panel = UI.Panel();
	FBharatUI::PlaceFull(Panel, Canvas, 0);
	FBharatUI::Place(Panel, UI.Column({ FBharatItem(UI.Text(BharatText::Get(TEXT("Settings.MoveHelp")), 15.f, EBharatUIColour::Paper, true), 0.f, HAlign_Center),
		FBharatItem(UI.Row({ UI.Button(BharatText::Get(TEXT("Common.Cancel")), [this]() { bLoaded = false; Close(); }),
			UI.Button(BharatText::Get(TEXT("Settings.SavePlaces")), [this]()
			{
				if (UBharatClientSettings* Settings = Sub<UBharatClientSettings>())
				{
					Settings->SetPrefs(Draft);
				}
				bLoaded = false;
				Close();
			}, EBharatButtonStyle::Primary) }), 0.f, HAlign_Center) }), FVector2D(0.5, 0), FVector2D(0.5, 0), FVector2D(0, 24), FVector2D::ZeroVector, 2);
	return Panel;
}
