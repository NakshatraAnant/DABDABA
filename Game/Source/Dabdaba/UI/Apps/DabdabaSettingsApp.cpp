// See DabdabaSettingsApp.h.

#include "UI/Apps/DabdabaSettingsApp.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaBackendSubsystem.h"
#include "Combat/DabdabaCombatPreferences.h"
#include "Dom/JsonObject.h"
#include "Engine/LocalPlayer.h"
#include "HAL/PlatformProcess.h"
#include "LiveOps/DabdabaStoreSubsystem.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "Platform/DabdabaConsentSubsystem.h"
#include "Platform/DabdabaGraphicsTierSubsystem.h"
#include "Platform/DabdabaPlatformTypes.h"
#include "Platform/DabdabaPushSubsystem.h"
#include "Social/DabdabaChatSubsystem.h"
#include "Social/DabdabaSafetySubsystem.h"
#include "Social/DabdabaVoiceSubsystem.h"
#include "UI/DabdabaHud.h"
#include "UI/DabdabaSafetyScreens.h"
#include "UI/DabdabaUIManager.h"

namespace
{
	constexpr int32 SettingsDialogZ = 60;

	UDabdabaCombatPreferences* CombatPrefs(const UUserWidget& Widget)
	{
		const ULocalPlayer* Player = Widget.GetOwningLocalPlayer();
		return Player ? Player->GetSubsystem<UDabdabaCombatPreferences>() : nullptr;
	}

	FText TierLabel(EDabdabaGraphicsTier Tier)
	{
		return DabdabaText::Get(TEXT("Settings.Tier.") + StaticEnum<EDabdabaGraphicsTier>()->GetNameStringByValue(static_cast<int64>(Tier)));
	}
}

const TCHAR* UDabdabaSettingsApp::PageId(EDabdabaSettingsPage InPage)
{
	switch (InPage)
	{
	case EDabdabaSettingsPage::Picture: return TEXT("Picture");
	case EDabdabaSettingsPage::Controls: return TEXT("Controls");
	case EDabdabaSettingsPage::Access: return TEXT("Access");
	case EDabdabaSettingsPage::Voice: return TEXT("Voice");
	case EDabdabaSettingsPage::Privacy: return TEXT("Privacy");
	case EDabdabaSettingsPage::Limits: return TEXT("Limits");
	case EDabdabaSettingsPage::Account: return TEXT("Account");
	default: return TEXT("Credits");
	}
}

bool UDabdabaSettingsApp::IsPin(const FString& Text)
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

void UDabdabaSettingsApp::SwapControls(FDabdabaClientPrefs& Prefs, bool bVehicle, FName Place, FName NewAction)
{
	const TArray<FDabdabaHudControl>& Defaults = FDabdabaHudControl::Defaults(bVehicle);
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
	for (const FDabdabaHudControl& Control : Defaults)
	{
		if (ActionIn(Control.Id) == NewAction)
		{
			Prefs.ControlSwaps.Add(Control.Id, Old);
			Prefs.ControlSwaps.Add(Place, NewAction);
			return;
		}
	}
}

void UDabdabaSettingsApp::OnShown()
{
	if (UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>())
	{
		Safety->OnListsChanged.AddUniqueDynamic(this, &UDabdabaSettingsApp::HandleChanged);
	}
	if (UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>())
	{
		Backend->RefreshProfile();
	}
}

void UDabdabaSettingsApp::HandleChanged()
{
	Redraw();
}

const FDabdabaClientPrefs& UDabdabaSettingsApp::GetPrefs() const
{
	static const FDabdabaClientPrefs Fallback;
	const UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>();
	return Settings ? Settings->GetPrefs() : Fallback;
}

void UDabdabaSettingsApp::ChangePrefs(TFunctionRef<void(FDabdabaClientPrefs&)> Change)
{
	if (UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>())
	{
		FDabdabaClientPrefs Prefs = Settings->GetPrefs();
		Change(Prefs);
		Settings->SetPrefs(Prefs);
	}
	Redraw();
}

UWidget* UDabdabaSettingsApp::PrefToggle(const FDabdabaUI& UI, const TCHAR* Key, bool FDabdabaClientPrefs::* Field)
{
	return UI.Toggle(DabdabaText::Get(Key), GetPrefs().*Field, [this, Field](bool bOn) { ChangePrefs([Field, bOn](FDabdabaClientPrefs& Prefs) { Prefs.*Field = bOn; }); });
}

UWidget* UDabdabaSettingsApp::BuildApp(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Pages;
	for (const EDabdabaSettingsPage Each : { EDabdabaSettingsPage::Picture, EDabdabaSettingsPage::Controls, EDabdabaSettingsPage::Access, EDabdabaSettingsPage::Voice, EDabdabaSettingsPage::Privacy, EDabdabaSettingsPage::Limits, EDabdabaSettingsPage::Account, EDabdabaSettingsPage::Credits })
	{
		Pages.Add(UI.Button(DabdabaText::Get(FString(TEXT("Settings.Page.")) + PageId(Each)), [this, Each]() { Page = Each; Redraw(); }, Each == Page ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Row));
	}
	UWidget* Body = nullptr;
	switch (Page)
	{
	case EDabdabaSettingsPage::Picture: Body = BuildPicture(UI); break;
	case EDabdabaSettingsPage::Controls: Body = BuildControls(UI); break;
	case EDabdabaSettingsPage::Access: Body = BuildAccess(UI); break;
	case EDabdabaSettingsPage::Voice: Body = BuildVoice(UI); break;
	case EDabdabaSettingsPage::Privacy: Body = BuildPrivacy(UI); break;
	case EDabdabaSettingsPage::Limits: Body = BuildLimits(UI); break;
	case EDabdabaSettingsPage::Account: Body = BuildAccount(UI); break;
	default: Body = BuildCredits(UI); break;
	}
	return UI.Row({ FDabdabaItem(UI.Sized(UI.Scroll(UI.Column(Pages, 6.f)), 170.f)), FDabdabaItem(MainScroll(UI, Body), 1.f) }, 18.f);
}

UWidget* UDabdabaSettingsApp::BuildPicture(const FDabdabaUI& UI)
{
	const UDabdabaGraphicsTierSubsystem* Graphics = Sub<UDabdabaGraphicsTierSubsystem>();
	if (!Graphics)
	{
		return UI.Space(1.f);
	}
	const bool bManual = Graphics->IsManualTier();
	return UI.Column({
		UI.Choice(DabdabaText::Get(TEXT("Settings.Tier")), { DabdabaText::Format(TEXT("Settings.TierAuto"), TierLabel(Graphics->GetAutomaticTier())), TierLabel(EDabdabaGraphicsTier::Standard), TierLabel(EDabdabaGraphicsTier::High), TierLabel(EDabdabaGraphicsTier::Ultra) },
			bManual ? static_cast<int32>(Graphics->GetTier()) + 1 : 0, [this](int32 Pick)
			{
				if (UDabdabaGraphicsTierSubsystem* Each = Sub<UDabdabaGraphicsTierSubsystem>())
				{
					Each->SetManualTier(Pick == 0, static_cast<EDabdabaGraphicsTier>(FMath::Max(0, Pick - 1)));
				}
				Redraw();
			}),
		UI.Small(DabdabaText::Get(TEXT("Settings.TierHelp"))),
		UI.Toggle(DabdabaText::Get(TEXT("Settings.BatterySaver")), Graphics->IsBatterySaver(), [this](bool bOn) { if (UDabdabaGraphicsTierSubsystem* Each = Sub<UDabdabaGraphicsTierSubsystem>()) { Each->SetBatterySaver(bOn); } Redraw(); }),
		Graphics->Can60Fps() ? UI.Toggle(DabdabaText::Get(TEXT("Settings.Fps60")), Graphics->Wants60Fps(), [this](bool bOn) { if (UDabdabaGraphicsTierSubsystem* Each = Sub<UDabdabaGraphicsTierSubsystem>()) { Each->SetWants60Fps(bOn); } Redraw(); }) : nullptr,
		UI.Button(DabdabaText::Get(TEXT("Settings.Benchmark")), [this]()
		{
			if (UDabdabaGraphicsTierSubsystem* Each = Sub<UDabdabaGraphicsTierSubsystem>())
			{
				Each->RunBenchmark();
				Close();
			}
		}, EDabdabaButtonStyle::Outline, 44.f, !Graphics->IsBenchmarkRunning()) });
}

UWidget* UDabdabaSettingsApp::BuildControls(const FDabdabaUI& UI)
{
	const FDabdabaClientPrefs& Prefs = GetPrefs();
	TArray<FDabdabaItem> Rows = {
		UI.Slider(DabdabaText::Get(TEXT("Settings.ControlSize")), Prefs.ControlScale, 0.8f, 1.4f, [this](float Value) { ChangePrefs([Value](FDabdabaClientPrefs& Each) { Each.ControlScale = Value; }); }),
		PrefToggle(UI, TEXT("Settings.LeftHanded"), &FDabdabaClientPrefs::bLeftHanded),
		PrefToggle(UI, TEXT("Settings.OneThumb"), &FDabdabaClientPrefs::bOneThumbDriving),
		PrefToggle(UI, TEXT("Settings.Haptics"), &FDabdabaClientPrefs::bHaptics) };
	if (const UDabdabaCombatPreferences* Combat = CombatPrefs(*this))
	{
		const FDabdabaCombatPrefs Now = Combat->GetPrefs();
		auto Change = [this](TFunction<void(FDabdabaCombatPrefs&)> Edit)
		{
			if (UDabdabaCombatPreferences* Each = CombatPrefs(*this))
			{
				FDabdabaCombatPrefs Next = Each->GetPrefs();
				Edit(Next);
				Each->SetPrefs(Next);
			}
			Redraw();
		};
		Rows.Add(UI.Slider(DabdabaText::Get(TEXT("Settings.Look")), Now.LookSensitivity, 0.2f, 3.f, [Change](float Value) { Change([Value](FDabdabaCombatPrefs& Each) { Each.LookSensitivity = Value; }); }));
		Rows.Add(UI.Slider(DabdabaText::Get(TEXT("Settings.AimAssist")), Now.AimAssistStrength, 0.f, 1.f, [Change](float Value) { Change([Value](FDabdabaCombatPrefs& Each) { Each.AimAssistStrength = Value; }); }));
		Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Settings.AutoFire")), Now.bAutoFire, [Change](bool bOn) { Change([bOn](FDabdabaCombatPrefs& Each) { Each.bAutoFire = bOn; }); }));
		Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Settings.CoverSnap")), Now.bCoverSnap, [Change](bool bOn) { Change([bOn](FDabdabaCombatPrefs& Each) { Each.bCoverSnap = bOn; }); }));
		Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Settings.Gyro")), Now.bGyroAim, [Change](bool bOn) { Change([bOn](FDabdabaCombatPrefs& Each) { Each.bGyroAim = bOn; }); }));
		if (Now.bGyroAim)
		{
			Rows.Add(UI.Slider(DabdabaText::Get(TEXT("Settings.GyroSpeed")), Now.GyroSensitivity, 0.2f, 3.f, [Change](float Value) { Change([Value](FDabdabaCombatPrefs& Each) { Each.GyroSensitivity = Value; }); }));
		}
	}
	Rows.Add(UI.Choice(DabdabaText::Get(TEXT("Settings.ControlSet")), { DabdabaText::Get(TEXT("Settings.OnFoot")), DabdabaText::Get(TEXT("Settings.Riding")) }, bVehicleControls ? 1 : 0, [this](int32 Pick) { bVehicleControls = Pick == 1; PickedSlot = NAME_None; Redraw(); }));
	// Remapping: pick a place on the screen, then what that place should do.
	Rows.Add(UI.Small(DabdabaText::Get(TEXT("Settings.RemapHelp"))));
	TArray<UWidget*> Slots;
	for (const FDabdabaHudControl& Control : FDabdabaHudControl::Defaults(bVehicleControls))
	{
		const FName Place = Control.Id;
		const FName* Swapped = Prefs.ControlSwaps.Find(Place);
		const FText Action = DabdabaText::Get(TEXT("Hud.Control.") + (Swapped ? *Swapped : Place).ToString());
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
				ChangePrefs([From, Place, bVehicle](FDabdabaClientPrefs& Each)
				{
					const FName* Other = Each.ControlSwaps.Find(Place);
					SwapControls(Each, bVehicle, From, Other ? *Other : Place);
				});
			}
			Redraw();
		}, Place == PickedSlot ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline));
	}
	Rows.Add(UI.Wrap(Slots, 6.f));
	Rows.Add(UI.Row({
		UI.Button(DabdabaText::Get(TEXT("Settings.MoveButtons")), [this]() { if (UDabdabaUIManager* Manager = GetManager()) { Manager->OpenScreen(UDabdabaLayoutScreen::StaticClass(), bVehicleControls ? TEXT("vehicle") : TEXT("foot"), SettingsDialogZ); } }, EDabdabaButtonStyle::Primary),
		UI.Button(DabdabaText::Get(TEXT("Settings.ResetControls")), [this]() { ChangePrefs([](FDabdabaClientPrefs& Each) { Each.ControlOffsets.Reset(); Each.ControlSwaps.Reset(); Each.ControlScale = 1.f; Each.bLeftHanded = false; }); }) }));
	return UI.Column(Rows);
}

UWidget* UDabdabaSettingsApp::BuildAccess(const FDabdabaUI& UI)
{
	const FDabdabaClientPrefs& Prefs = GetPrefs();
	TArray<FText> Languages;
	for (const FString& Each : DabdabaText::Languages())
	{
		Languages.Add(DabdabaText::Get(TEXT("Settings.Language.") + Each));
	}
	return UI.Column({
		UI.Choice(DabdabaText::Get(TEXT("Settings.Language")), Languages, FMath::Max(0, DabdabaText::Languages().IndexOfByKey(Prefs.Language)), [this](int32 Pick) { ChangePrefs([Pick](FDabdabaClientPrefs& Each) { Each.Language = DabdabaText::Languages()[Pick]; }); }),
		UI.Choice(DabdabaText::Get(TEXT("Settings.TextSize")), { DabdabaText::Get(TEXT("Settings.Text.Normal")), DabdabaText::Get(TEXT("Settings.Text.Large")), DabdabaText::Get(TEXT("Settings.Text.Largest")) }, Prefs.TextScaleStep, [this](int32 Pick) { ChangePrefs([Pick](FDabdabaClientPrefs& Each) { Each.TextScaleStep = Pick; }); }),
		UI.Choice(DabdabaText::Get(TEXT("Settings.ColourBlind")), { DabdabaText::Get(TEXT("Common.Off")), DabdabaText::Get(TEXT("Settings.Protanopia")), DabdabaText::Get(TEXT("Settings.Deuteranopia")), DabdabaText::Get(TEXT("Settings.Tritanopia")) }, static_cast<int32>(Prefs.ColourBlind), [this](int32 Pick) { ChangePrefs([Pick](FDabdabaClientPrefs& Each) { Each.ColourBlind = static_cast<EDabdabaColourBlindMode>(Pick); }); }),
		PrefToggle(UI, TEXT("Settings.Subtitles"), &FDabdabaClientPrefs::bSubtitles),
		PrefToggle(UI, TEXT("Settings.SpeakerNames"), &FDabdabaClientPrefs::bSpeakerNames),
		PrefToggle(UI, TEXT("Settings.SoundCues"), &FDabdabaClientPrefs::bVisualSoundCues),
		PrefToggle(UI, TEXT("Settings.QuickPhrases"), &FDabdabaClientPrefs::bQuickPhrases),
		PrefToggle(UI, TEXT("Settings.Immersive"), &FDabdabaClientPrefs::bImmersive),
		UI.Slider(DabdabaText::Get(TEXT("Settings.ScreenShake")), Prefs.ScreenShake, 0.f, 1.f, [this](float Value) { ChangePrefs([Value](FDabdabaClientPrefs& Each) { Each.ScreenShake = Value; }); }) });
}

UWidget* UDabdabaSettingsApp::BuildVoice(const FDabdabaUI& UI)
{
	const UDabdabaVoiceSubsystem* Voice = Sub<UDabdabaVoiceSubsystem>();
	const EDabdabaVoiceStatus VoiceStatus = Voice ? Voice->GetStatus() : EDabdabaVoiceStatus::NotConnected;
	const bool bReady = VoiceStatus == EDabdabaVoiceStatus::Available;
	// D-223: voice stays off until an adult is verified and a server is connected, and the reason is always said here.
	TArray<FDabdabaItem> Rows = { UI.Marked(UI.Row({ FDabdabaItem(UI.Icon(bReady ? EDabdabaShape::Mic : EDabdabaShape::MicOff, bReady ? EDabdabaUIColour::Teal : EDabdabaUIColour::Saffron, 22.f), 0.f, HAlign_Center, VAlign_Center),
		FDabdabaItem(UI.Para(DabdabaText::Get(UDabdabaVoiceSubsystem::GetStatusKey(VoiceStatus)), EDabdabaUIColour::Paper, 15.f), 1.f) }), bReady ? EDabdabaUIColour::Teal : EDabdabaUIColour::Saffron),
		UI.Small(DabdabaText::Get(TEXT("Settings.VoiceRule"))) };
	if (Voice && VoiceStatus != EDabdabaVoiceStatus::NeedsAgeCheck)
	{
		Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Settings.VoiceOn")), Voice->IsEnabled(), [this](bool bOn) { if (UDabdabaVoiceSubsystem* Each = Sub<UDabdabaVoiceSubsystem>()) { Each->SetEnabled(bOn); } Redraw(); }));
		Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Settings.PushToTalk")), Voice->IsPushToTalk(), [this](bool bOn) { if (UDabdabaVoiceSubsystem* Each = Sub<UDabdabaVoiceSubsystem>()) { Each->SetPushToTalk(bOn); } Redraw(); }));
		Rows.Add(UI.Slider(DabdabaText::Get(TEXT("Settings.VoiceVolume")), Voice->GetVolume(), 0.f, 1.f, [this](float Value) { if (UDabdabaVoiceSubsystem* Each = Sub<UDabdabaVoiceSubsystem>()) { Each->SetVolume(Value); } }));
	}
	Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Settings.MaskWords")), GetPrefs().bMaskProfanity, [this](bool bOn)
	{
		ChangePrefs([bOn](FDabdabaClientPrefs& Each) { Each.bMaskProfanity = bOn; });
		if (UDabdabaChatSubsystem* Chat = Sub<UDabdabaChatSubsystem>())
		{
			Chat->SetMaskProfanity(bOn);
		}
	}));
	if (const UDabdabaSafetySubsystem* Safety = Sub<UDabdabaSafetySubsystem>())
	{
		Rows.Add(UI.Section(DabdabaText::Format(TEXT("Settings.Blocked"), Safety->GetBlockedUsers().Num())));
		const UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer());
		for (const FString& Id : Safety->GetBlockedUsers())
		{
			// A blocked player who was never a contact has only an id here; names are not kept after a block.
			const FDabdabaPhoneContact* Known = Phone ? Phone->GetContacts().FindByPredicate([&Id](const FDabdabaPhoneContact& Each) { return Each.UserId == Id; }) : nullptr;
			Rows.Add(UI.Row({ FDabdabaItem(UI.Text(Known ? FText::FromString(Known->Name) : DabdabaText::Format(TEXT("Settings.BlockedPlayer"), FText::FromString(Id.Right(6)))), 1.f, HAlign_Fill, VAlign_Center),
				UI.Button(DabdabaText::Get(TEXT("Settings.Unblock")), [this, Id]() { if (UDabdabaSafetySubsystem* Each = Sub<UDabdabaSafetySubsystem>()) { Each->SetBlocked(Id, false); } Redraw(); }) }));
		}
	}
	return UI.Column(Rows);
}

UWidget* UDabdabaSettingsApp::BuildPrivacy(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Rows = { UI.Para(DabdabaText::Get(TEXT("Consent.Rights"))) };
	const UDabdabaConsentSubsystem* Consent = Sub<UDabdabaConsentSubsystem>();
	if (Consent)
	{
		const FDabdabaConsentState Now = Consent->GetConsent();
		auto Set = [this](TFunction<void(FDabdabaConsentState&)> Edit)
		{
			if (UDabdabaConsentSubsystem* Each = Sub<UDabdabaConsentSubsystem>())
			{
				FDabdabaConsentState Next = Each->GetConsent();
				Edit(Next);
				Each->SetConsent(Next.bAnalytics, Next.bCrashReports, Next.bPersonalisedAds);
			}
			Redraw();
		};
		Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Consent.Crash")), Now.bCrashReports, [Set](bool bOn) { Set([bOn](FDabdabaConsentState& Each) { Each.bCrashReports = bOn; }); }));
		if (Consent->CanOfferTracking())
		{
			Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Consent.Analytics")), Now.bAnalytics, [Set](bool bOn) { Set([bOn](FDabdabaConsentState& Each) { Each.bAnalytics = bOn; }); }));
			Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Consent.Ads")), Now.bPersonalisedAds, [Set](bool bOn) { Set([bOn](FDabdabaConsentState& Each) { Each.bPersonalisedAds = bOn; }); }));
		}
		else
		{
			Rows.Add(UI.Small(DabdabaText::Get(TEXT("Consent.MinorNote"))));
		}
	}
	if (UDabdabaPlatformSettings::Get()->HasPrivacyPolicy())
	{
		Rows.Add(UI.Button(DabdabaText::Get(TEXT("Consent.ReadPolicy")), []() { FPlatformProcess::LaunchURL(*UDabdabaPlatformSettings::Get()->PrivacyPolicyUrl, nullptr, nullptr); }));
	}
	if (const UDabdabaPushSubsystem* Push = Sub<UDabdabaPushSubsystem>())
	{
		Rows.Add(UI.Section(DabdabaText::Get(TEXT("Settings.Push"))));
		Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Settings.PushOn")), Push->IsPushEnabled(), [this](bool bOn) { if (UDabdabaPushSubsystem* Each = Sub<UDabdabaPushSubsystem>()) { Each->MarkOptInOffered(); Each->SetPushEnabled(bOn); } Redraw(); }));
		for (const FString& Topic : UDabdabaPushSubsystem::KnownTopics())
		{
			Rows.Add(UI.Toggle(DabdabaText::Get(TEXT("Settings.Topic.") + Topic), Push->IsTopicOn(Topic), [this, Topic](bool bOn) { if (UDabdabaPushSubsystem* Each = Sub<UDabdabaPushSubsystem>()) { Each->SetTopic(Topic, bOn); } Redraw(); }, Push->IsPushEnabled()));
		}
	}
	return UI.Column(Rows);
}

UWidget* UDabdabaSettingsApp::BuildLimits(const FDabdabaUI& UI)
{
	const UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>();
	if (!Backend)
	{
		return UI.Space(1.f);
	}
	const FDabdabaAccountProfile& Profile = Backend->GetProfile();
	if (LimitMinutes < 0)
	{
		LimitMinutes = static_cast<int32>(Profile.DailyLimitSeconds / 60);
	}
	const int32 Options[] = { 0, 60, 120, 180, 240 };
	TArray<FText> Labels;
	int32 Chosen = 0;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Options); ++Index)
	{
		Labels.Add(Options[Index] == 0 ? DabdabaText::Get(TEXT("Settings.NoLimit")) : DabdabaText::Format(TEXT("Settings.Hours"), Options[Index] / 60));
		Chosen = Options[Index] == LimitMinutes ? Index : Chosen;
	}
	return UI.Column({
		UI.Para(DabdabaText::Format(TEXT("Settings.PlayedToday"), Profile.PlaytimeTodaySeconds / 3600, Profile.PlaytimeTodaySeconds % 3600 / 60), EDabdabaUIColour::Paper),
		UI.Choice(DabdabaText::Get(TEXT("Settings.DailyLimit")), Labels, Chosen, [this](int32 Pick) { const int32 Minutes[] = { 0, 60, 120, 180, 240 }; LimitMinutes = Minutes[Pick]; Redraw(); }),
		UI.Para(DabdabaText::Get(TEXT("Settings.PinHelp"))),
		UI.Input(DabdabaText::Get(TEXT("Settings.Pin")), Pin, [this](const FString& Text) { Pin = Text; }, 6, true),
		UI.Button(DabdabaText::Get(TEXT("Settings.SaveLimit")), [this]()
		{
			if (!Pin.IsEmpty() && !IsPin(Pin))
			{
				SetStatus(DabdabaText::Get(TEXT("Settings.BadPin")), true);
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
				SetStatus(DabdabaText::Get(TEXT("Settings.LimitSaved")), false);
				if (UDabdabaBackendSubsystem* Each = Sub<UDabdabaBackendSubsystem>())
				{
					Each->RefreshProfile();
				}
				Redraw();
			});
		}, EDabdabaButtonStyle::Primary, 44.f, Pending == 0) });
}

UWidget* UDabdabaSettingsApp::BuildAccount(const FDabdabaUI& UI)
{
	const ADabdabaPlayerState* State = GetDabdabaPlayerState();
	TArray<FDabdabaItem> Rows;
	if (State && State->GetProfile().bIsModerator)
	{
		Rows.Add(UI.Button(DabdabaText::Get(TEXT("App.Moderation.Title")), [this]() { if (UDabdabaUIManager* Manager = GetManager()) { Manager->OpenScreen(UDabdabaModerationScreen::StaticClass(), FString(), SettingsDialogZ); } }, EDabdabaButtonStyle::Primary));
	}
	const UDabdabaStoreSubsystem* Store = Sub<UDabdabaStoreSubsystem>();
	TArray<UWidget*> Papers = { UI.Button(DabdabaText::Get(TEXT("Settings.WallpaperPlain")), [this]() { if (UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer())) { Phone->SetWallpaper(NAME_None); } Redraw(); }) };
	if (Store)
	{
		for (const FDabdabaStoreOffer& Offer : Store->GetCosmetics())
		{
			if (Offer.Kind == TEXT("phone_wallpaper") && Offer.bOwned)
			{
				const FName Id(*Offer.Id);
				Papers.Add(UI.Button(FText::FromString(Offer.DisplayName), [this, Id]() { if (UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer())) { Phone->SetWallpaper(Id); } Redraw(); }));
			}
		}
	}
	Rows.Add(UI.Section(DabdabaText::Get(TEXT("Settings.Wallpaper"))));
	Rows.Add(UI.Wrap(Papers, 6.f));
	Rows.Add(UI.Section(DabdabaText::Get(TEXT("Settings.YourData"))));
	Rows.Add(UI.Para(DabdabaText::Get(TEXT("Settings.DataHelp"))));
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Settings.Export")), [this]()
	{
		CallRpc(TEXT("account_export_data"), MakeShared<FJsonObject>(), [this](const FJsonObject& Reply)
		{
			const FString File = FPaths::ProjectSavedDir() / TEXT("MyData.json");
			const bool bOk = FFileHelper::SaveStringToFile(DabdabaBackendJson::Write(MakeShared<FJsonObject>(Reply)), *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			SetStatus(bOk ? DabdabaText::Format(TEXT("Settings.Exported"), FText::FromString(FPaths::ConvertRelativePathToFull(File))) : DabdabaText::Get(TEXT("Settings.ExportFailed")), !bOk);
			Redraw();
		});
	}, EDabdabaButtonStyle::Outline, 44.f, Pending == 0));
	Rows.Add(UI.Row({
		UI.Button(DabdabaText::Get(TEXT("Settings.Delete")), [this]()
		{
			Confirm(DabdabaText::Get(TEXT("Settings.Delete")), DabdabaText::Get(TEXT("Settings.DeleteBody")), DabdabaText::Get(TEXT("Settings.DeleteYes")), [this]()
			{
				const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
				Payload->SetBoolField(TEXT("confirm"), true);
				CallRpc(TEXT("account_delete_request"), Payload, [this](const FJsonObject&) { SetStatus(DabdabaText::Get(TEXT("Settings.DeleteAsked")), false); Redraw(); });
			});
		}, EDabdabaButtonStyle::Danger, 44.f, Pending == 0),
		UI.Button(DabdabaText::Get(TEXT("Settings.DeleteCancel")), [this]() { CallRpc(TEXT("account_delete_cancel"), MakeShared<FJsonObject>(), [this](const FJsonObject&) { SetStatus(DabdabaText::Get(TEXT("Settings.DeleteCancelled")), false); Redraw(); }); }, EDabdabaButtonStyle::Outline, 44.f, Pending == 0) }));
	if (State && !State->GetCharacterId().IsEmpty())
	{
		const FString Name = State->GetPublicName().ToString();
		Rows.Add(UI.Section(DabdabaText::Get(TEXT("Settings.Retire")), EDabdabaUIColour::Siren));
		Rows.Add(UI.Para(DabdabaText::Format(TEXT("Settings.RetireHelp"), FText::FromString(Name))));
		Rows.Add(UI.Input(DabdabaText::Get(TEXT("Settings.RetireHint")), RetireText, [this](const FString& Text) { RetireText = Text; }, 40));
		Rows.Add(UI.Button(DabdabaText::Get(TEXT("Settings.RetireYes")), [this]()
		{
			const ADabdabaPlayerState* Me = GetDabdabaPlayerState();
			UDabdabaBackendSubsystem* Backend = Sub<UDabdabaBackendSubsystem>();
			const FString MyName = Me ? Me->GetPublicName().ToString() : FString();
			if (!Backend || RetireText.TrimStartAndEnd() != MyName)
			{
				SetStatus(DabdabaText::Reason(TEXT("confirm_required")), true);
				return;
			}
			Confirm(DabdabaText::Get(TEXT("Settings.Retire")), DabdabaText::Get(TEXT("Settings.RetireBody")), DabdabaText::Get(TEXT("Settings.RetireYes")), [this, MyName]()
			{
				const ADabdabaPlayerState* Each = GetDabdabaPlayerState();
				UDabdabaBackendSubsystem* Server = Sub<UDabdabaBackendSubsystem>();
				if (Each && Server)
				{
					FDabdabaRpcCompleteDynamic Done;
					Done.BindDynamic(this, &UDabdabaSettingsApp::HandleRetired);
					Server->RequestPermanentDeath(Each->GetCharacterId(), MyName, RetireText.TrimStartAndEnd(), Done);
				}
			});
		}, EDabdabaButtonStyle::Danger));
	}
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Settings.SignOut")), [this]()
	{
		Confirm(DabdabaText::Get(TEXT("Settings.SignOut")), DabdabaText::Get(TEXT("Settings.SignOutBody")), DabdabaText::Get(TEXT("Settings.SignOut")), [this]()
		{
			if (UDabdabaBackendSubsystem* Each = Sub<UDabdabaBackendSubsystem>())
			{
				Each->SignOut();
			}
		});
	}));
	return UI.Column(Rows);
}

void UDabdabaSettingsApp::HandleRetired(const FDabdabaRpcResultBP& Result)
{
	SetStatus(Result.bOk ? DabdabaText::Get(TEXT("Settings.Retired")) : DabdabaText::Reason(Result.Reason), !Result.bOk);
	Redraw();
}

UWidget* UDabdabaSettingsApp::BuildCredits(const FDabdabaUI& UI)
{
	return UI.Column({
		UI.Heading(DabdabaText::Get(TEXT("Title.Name")), 30.f),
		UI.Para(DabdabaText::Get(TEXT("Credits.Fiction"))),
		UI.Section(DabdabaText::Get(TEXT("Credits.Map"))),
		// The licence asks for this credit; it is also on every map view.
		UI.Text(DabdabaText::MapCredit(), 15.f, EDabdabaUIColour::Paper, true),
		UI.Para(DabdabaText::Get(TEXT("Credits.MapBody"))),
		UI.Button(DabdabaText::Get(TEXT("Credits.OpenLicence")), []() { FPlatformProcess::LaunchURL(TEXT("https://www.openstreetmap.org/copyright"), nullptr, nullptr); }),
		UI.Section(DabdabaText::Get(TEXT("Credits.Elevation"))),
		UI.Para(DabdabaText::Get(TEXT("Credits.ElevationBody"))),
		UI.Section(DabdabaText::Get(TEXT("Credits.Fonts"))),
		UI.Para(DabdabaText::Get(TEXT("Credits.FontsBody"))),
		UI.Section(DabdabaText::Get(TEXT("Credits.Engine"))),
		UI.Para(DabdabaText::Get(TEXT("Credits.EngineBody"))) });
}

UWidget* UDabdabaLayoutScreen::Build(const FDabdabaUI& UI)
{
	if (!bLoaded)
	{
		const UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>();
		Draft = Settings ? Settings->GetPrefs() : FDabdabaClientPrefs();
		bLoaded = true;
	}
	Canvas = UI.Canvas(FVector2D(844.0, 390.0), [this](FDabdabaPainter& P)
	{
		const FVector2f Size = P.Size();
		const TArray<FDabdabaHudControl> Controls = FDabdabaHudControl::Layout(IsVehicle(), Draft);
		for (int32 Index = 0; Index < Controls.Num(); ++Index)
		{
			const FVector2f Centre = Size * FVector2f(Controls[Index].Anchor) + FVector2f(Controls[Index].Centre);
			P.Circle(Centre, Controls[Index].Size * 0.5f, UDabdabaUIStyle::Colour(Index == Held ? EDabdabaUIColour::Saffron : EDabdabaUIColour::Card));
			P.NextLayer();
			P.Ring(Centre, Controls[Index].Size * 0.5f, UDabdabaUIStyle::Colour(EDabdabaUIColour::Paper), 2.f);
			P.Text(DabdabaText::Get(TEXT("Hud.Control.") + Controls[Index].Id.ToString()), Centre, UDabdabaUIStyle::Body(12.f, true), UDabdabaUIStyle::Colour(Index == Held ? EDabdabaUIColour::Ink : EDabdabaUIColour::Paper), true);
		}
	});
	Canvas->SetVisibility(ESlateVisibility::Visible);
	Canvas->OnPointer = [this](EDabdabaPointerPhase Phase, const FVector2f& Local, const FVector2f& Size)
	{
		const TArray<FDabdabaHudControl> Controls = FDabdabaHudControl::Layout(IsVehicle(), Draft);
		if (Phase == EDabdabaPointerPhase::Down)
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
		else if (Phase == EDabdabaPointerPhase::Move && Held != INDEX_NONE)
		{
			// Offsets belong to the place, not to the action now in it, and are stored before mirroring.
			const FName Place = FDabdabaHudControl::Defaults(IsVehicle())[Held].Id;
			const FVector2D Step((Local.X - LastAt.X) * (Draft.bLeftHanded ? -1.f : 1.f), Local.Y - LastAt.Y);
			Draft.ControlOffsets.FindOrAdd(Place) += Step;
			Draft = UDabdabaClientSettings::Sanitize(Draft);
		}
		else if (Phase == EDabdabaPointerPhase::Up)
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
	FDabdabaUI::PlaceFull(Panel, Canvas, 0);
	FDabdabaUI::Place(Panel, UI.Column({ FDabdabaItem(UI.Text(DabdabaText::Get(TEXT("Settings.MoveHelp")), 15.f, EDabdabaUIColour::Paper, true), 0.f, HAlign_Center),
		FDabdabaItem(UI.Row({ UI.Button(DabdabaText::Get(TEXT("Common.Cancel")), [this]() { bLoaded = false; Close(); }),
			UI.Button(DabdabaText::Get(TEXT("Settings.SavePlaces")), [this]()
			{
				if (UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>())
				{
					Settings->SetPrefs(Draft);
				}
				bLoaded = false;
				Close();
			}, EDabdabaButtonStyle::Primary) }), 0.f, HAlign_Center) }), FVector2D(0.5, 0), FVector2D(0.5, 0), FVector2D(0, 24), FVector2D::ZeroVector, 2);
	return Panel;
}
