// See BharatHud.h. Input from the controls is in BharatHudInput.cpp.

#include "UI/BharatHud.h"

#include "Character/BharatCharacter.h"
#include "Character/BharatInjuryComponent.h"
#include "Combat/BharatCombatComponent.h"
#include "Core/BharatSettings.h"
#include "Core/BharatTimeSubsystem.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Engine/World.h"
#include "Jobs/BharatJobComponent.h"
#include "Law/BharatWantedComponent.h"
#include "Net/BharatPlayerController.h"
#include "Phone/BharatPhoneComponent.h"
#include "Social/BharatVoiceSubsystem.h"
#include "UI/BharatClientSettings.h"
#include "UI/BharatMapSubsystem.h"
#include "UI/BharatUIManager.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "World/BharatWeatherSubsystem.h"
#include "World/BharatZoneSubsystem.h"

namespace
{
	constexpr float MiniMapSize = 96.f;
	constexpr float MiniMapCmPerUnit = 250.f;

	void SetShown(UWidget* Widget, bool bShown)
	{
		if (Widget)
		{
			Widget->SetVisibility(bShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
		}
	}
}

const TArray<FBharatHudControl>& FBharatHudControl::Defaults(bool bVehicle)
{
	static const FVector2D Corner(1.0, 1.0);
	static const TArray<FBharatHudControl> Foot = {
		{ TEXT("run"), Corner, FVector2D(-118, -48), 60.f },
		{ TEXT("jump"), Corner, FVector2D(-48, -48), 60.f },
		{ TEXT("attack"), Corner, FVector2D(-48, -118), 60.f },
		{ TEXT("aim"), Corner, FVector2D(-118, -118), 60.f },
		{ TEXT("weapon"), Corner, FVector2D(-181, -40), 46.f },
		{ TEXT("emote"), Corner, FVector2D(-235, -40), 46.f },
		{ TEXT("chat"), Corner, FVector2D(-289, -40), 46.f } };
	static const TArray<FBharatHudControl> Vehicle = {
		{ TEXT("horn"), Corner, FVector2D(-118, -118), 60.f },
		{ TEXT("throttle"), Corner, FVector2D(-48, -118), 60.f },
		{ TEXT("gear_up"), Corner, FVector2D(-118, -48), 60.f },
		{ TEXT("brake"), Corner, FVector2D(-48, -48), 60.f },
		{ TEXT("exit"), Corner, FVector2D(-181, -40), 46.f },
		{ TEXT("indicator"), Corner, FVector2D(-235, -40), 46.f },
		{ TEXT("gear_down"), Corner, FVector2D(-289, -40), 46.f } };
	return bVehicle ? Vehicle : Foot;
}

TArray<FBharatHudControl> FBharatHudControl::Layout(bool bVehicle, const FBharatClientPrefs& Prefs)
{
	TArray<FBharatHudControl> Controls = Defaults(bVehicle);
	for (FBharatHudControl& Control : Controls)
	{
		const FName Slot = Control.Id;
		const FName* Swapped = Prefs.ControlSwaps.Find(Slot);
		if (Swapped && Defaults(bVehicle).ContainsByPredicate([Swapped](const FBharatHudControl& Each) { return Each.Id == *Swapped; }))
		{
			Control.Id = *Swapped;
		}
		Control.Centre = Control.Centre * Prefs.ControlScale + Prefs.ControlOffsets.FindRef(Slot);
		// A touch target never goes below 44 units, whatever the chosen size.
		Control.Size = FMath::Max(Control.Size * Prefs.ControlScale, UBharatUIStyle::MinTouch);
		if (Prefs.bLeftHanded)
		{
			Control.Anchor.X = 1.0 - Control.Anchor.X;
			Control.Centre.X = -Control.Centre.X;
		}
	}
	return Controls;
}

const FBharatClientPrefs& UBharatHud::GetPrefs() const
{
	static const FBharatClientPrefs Fallback;
	const UBharatClientSettings* Settings = Sub<UBharatClientSettings>();
	return Settings ? Settings->GetPrefs() : Fallback;
}

void UBharatHud::OnShown()
{
	if (UBharatClientSettings* Settings = Sub<UBharatClientSettings>())
	{
		Settings->OnPrefsChanged.AddUniqueDynamic(this, &UBharatHud::HandlePrefs);
	}
	Reveal();
}

void UBharatHud::OnClosed()
{
	if (UBharatClientSettings* Settings = Sub<UBharatClientSettings>())
	{
		Settings->OnPrefsChanged.RemoveAll(this);
	}
	if (ABharatVehiclePawn* Vehicle = LastDriven.Get())
	{
		Vehicle->SetThrottleInput(0.f);
		Vehicle->SetSteeringInput(0.f);
	}
}

void UBharatHud::HandlePrefs()
{
	Redraw();
}

void UBharatHud::Say(const FText& Words, double Seconds)
{
	Subtitle = Words;
	SubtitleUntil = FPlatformTime::Seconds() + Seconds;
}

ABharatVehiclePawn* UBharatHud::GetVehicle() const
{
	const ABharatCharacter* Character = GetBharatCharacter();
	return Character ? Cast<ABharatVehiclePawn>(Character->GetCurrentVehicle()) : nullptr;
}

ABharatVehiclePawn* UBharatHud::GetDrivenVehicle() const
{
	ABharatVehiclePawn* Vehicle = GetVehicle();
	return Vehicle && Vehicle->GetDriver() == GetBharatCharacter() ? Vehicle : nullptr;
}

uint32 UBharatHud::Signature() const
{
	const ABharatCharacter* Character = GetBharatCharacter();
	const UBharatCombatComponent* Combat = UBharatCombatComponent::Get(Character);
	return 1u | (GetVehicle() ? 2u : 0u) | (GetDrivenVehicle() ? 4u : 0u) | (Character && Character->IsDowned() ? 8u : 0u) | (Combat && Combat->IsDrawn() ? 16u : 0u);
}

bool UBharatHud::ShowsQuietParts() const
{
	const UBharatWantedComponent* Wanted = UBharatWantedComponent::Get(GetBharatCharacter());
	return !GetPrefs().bImmersive || FPlatformTime::Seconds() < RevealUntil || (Wanted && Wanted->GetFirLevel() > 0);
}

UWidget* UBharatHud::BuildTopLeft(const FBharatUI& UI)
{
	MiniMap = UI.Canvas(FVector2D(MiniMapSize, MiniMapSize), [this](FBharatPainter& P)
	{
		const FVector2f Centre = P.Size() * 0.5f;
		const float Radius = FMath::Min(Centre.X, Centre.Y) - 1.f;
		P.Circle(Centre, Radius, UBharatUIStyle::Colour(EBharatUIColour::HudShade));
		P.NextLayer();
		const APlayerController* Controller = GetOwningPlayer();
		const AActor* View = Controller ? Controller->GetViewTarget() : nullptr;
		const UWorld* World = GetWorld();
		const UBharatMapSubsystem* Map = World ? World->GetSubsystem<UBharatMapSubsystem>() : nullptr;
		if (Map && View)
		{
			FBharatMapView Window;
			Window.CentreCm = FVector2D(View->GetActorLocation());
			Window.CmPerUnit = MiniMapCmPerUnit;
			Window.ClipRadius = Radius;
			Map->Draw(P, Window, false);
			P.NextLayer();
			P.PlayerArrow(Centre, static_cast<float>(View->GetActorRotation().Yaw), 8.f, UBharatUIStyle::Colour(EBharatUIColour::Paper));
		}
		P.Ring(Centre, Radius, UBharatUIStyle::Colour(EBharatUIColour::Paper).CopyWithNewOpacity(0.6f), 1.f);
	});
	UBharatButton* MapButton = UI.Tappable(UI.Sized(MiniMap, MiniMapSize, MiniMapSize), [this]()
	{
		if (UBharatUIManager* Manager = GetManager())
		{
			Manager->OpenApp(BharatPhoneApps::Map, FString());
		}
	}, EBharatButtonStyle::Bare, FMargin(0.f), MiniMapSize * 0.5f);
	ZoneText = UI.Hud(FText::GetEmpty(), 14.f, EBharatUIColour::Paper, true);
	TimeText = UI.Hud(FText::GetEmpty(), 12.f);
	TaskText = UI.Hud(FText::GetEmpty(), 13.f, EBharatUIColour::Paper, true);
	TaskText->SetAutoWrapText(true);
	TaskBox = UI.Sized(UI.Box(UI.Row({ FBharatItem(UI.Icon(EBharatShape::Star, EBharatUIColour::Saffron, 12.f), 0.f, HAlign_Center, VAlign_Center), FBharatItem(TaskText.Get(), 1.f) }, 6.f), EBharatUIColour::HudShade, 8.f, FMargin(8.f, 4.f)), 240.f);
	UVerticalBox* Info = UI.Column({ ZoneText.Get(), TimeText.Get() }, 0.f);
	InfoBox = Info;
	// The map credit stays even in immersive mode, because the minimap does.
	return UI.Row({ MapButton, FBharatItem(UI.Column({ Info, UI.Hud(BharatText::MapCredit(), 12.f, EBharatUIColour::Muted), TaskBox.Get() }, 2.f), 0.f, HAlign_Left, VAlign_Top) }, 10.f);
}

UWidget* UBharatHud::BuildTopRight(const FBharatUI& UI)
{
	MoneyText = UI.Hud(FText::GetEmpty(), 13.f, EBharatUIColour::Paper, true);
	UnreadText = UI.Hud(FText::GetEmpty(), 12.f, EBharatUIColour::Saffron, true);
	UWidget* Voice = UI.Canvas(FVector2D(20.0, 20.0), [this](FBharatPainter& P)
	{
		const UBharatVoiceSubsystem* VoiceChat = Sub<UBharatVoiceSubsystem>();
		const bool bReady = VoiceChat && VoiceChat->GetStatus() == EBharatVoiceStatus::Available;
		const EBharatUIColour Colour = !bReady ? EBharatUIColour::Faint : (VoiceChat->IsTalking() ? EBharatUIColour::Teal : EBharatUIColour::Paper);
		P.Shape(bReady ? EBharatShape::Mic : EBharatShape::MicOff, P.Size() * 0.5f, P.Size().Y * 0.45f, UBharatUIStyle::Colour(Colour));
	});
	UBharatButton* VoiceButton = UI.HoldButton(FText::GetEmpty(), [this](bool bDown)
	{
		UBharatVoiceSubsystem* VoiceChat = Sub<UBharatVoiceSubsystem>();
		if (VoiceChat && VoiceChat->GetStatus() == EBharatVoiceStatus::Available)
		{
			VoiceChat->SetPushToTalkHeld(bDown);
		}
		else if (VoiceChat && bDown)
		{
			// A plain reason beats a dead button: voice is off for everyone until age can be verified (D-223).
			Say(BharatText::Get(UBharatVoiceSubsystem::GetStatusKey(VoiceChat->GetStatus())), 5.0);
		}
	}, UBharatUIStyle::MinTouch);
	UWidget* PhoneButton = UI.IconButton(EBharatShape::Phone, [this]()
	{
		Reveal();
		if (UBharatUIManager* Manager = GetManager())
		{
			Manager->OpenPhone();
		}
	}, EBharatButtonStyle::Hud, UBharatUIStyle::MinTouch, 10.f);
	return UI.Row({ FBharatItem(MoneyText.Get(), 0.f, HAlign_Right, VAlign_Center),
		UI.Stack({ VoiceButton, FBharatItem(Voice, 0.f, HAlign_Center, VAlign_Center) }),
		UI.Stack({ PhoneButton, FBharatItem(UnreadText.Get(), 0.f, HAlign_Right, VAlign_Top) }) });
}

UWidget* UBharatHud::BuildStrip(const FBharatUI& UI)
{
	SpeedText = UI.Heading(FText::GetEmpty(), 30.f);
	GearText = UI.Heading(FText::GetEmpty(), 30.f);
	FuelText = UI.Heading(FText::GetEmpty(), 30.f);
	HelmetText = UI.Hud(FText::GetEmpty(), 12.f, EBharatUIColour::Teal, true);
	PillionText = UI.Hud(FText::GetEmpty(), 12.f);
	auto Dial = [&UI](UTextBlock* Value, const TCHAR* Key)
	{
		return UI.Column({ FBharatItem(Value, 0.f, HAlign_Center), FBharatItem(UI.Hud(BharatText::Get(Key), 12.f), 0.f, HAlign_Center) }, 0.f);
	};
	UWidget* Belt = UI.Tappable(UI.Column({ FBharatItem(HelmetText.Get(), 0.f, HAlign_Center), FBharatItem(PillionText.Get(), 0.f, HAlign_Center) }, 2.f), [this]()
	{
		if (ABharatCharacter* Character = GetBharatCharacter())
		{
			Character->ServerSetSeatbelt(!Character->IsWearingSeatbelt());
		}
	}, EBharatButtonStyle::Bare, FMargin(2.f));
	return UI.Box(UI.Row({ Dial(SpeedText, TEXT("Hud.Kmh")), Dial(GearText, TEXT("Hud.Gear")), Dial(FuelText, TEXT("Hud.Fuel")), FBharatItem(Belt, 0.f, HAlign_Center, VAlign_Center) }, 14.f),
		EBharatUIColour::HudShade, 10.f, FMargin(14.f, 4.f));
}

UWidget* UBharatHud::BuildDowned(const FBharatUI& UI)
{
	DownedText = UI.Para(FText::GetEmpty(), EBharatUIColour::Paper);
	auto Injuries = [this]() { const ABharatCharacter* Character = GetBharatCharacter(); return Character ? Character->GetInjuries() : nullptr; };
	return UI.Sized(UI.Box(UI.Column({
		UI.Heading(BharatText::Get(TEXT("Downed.Title")), 30.f, EBharatUIColour::Siren),
		DownedText.Get(),
		UI.Row({
			FBharatItem(UI.Button(BharatText::Get(TEXT("Downed.Ambulance")), [Injuries]() { if (UBharatInjuryComponent* Each = Injuries()) { Each->ServerCallAmbulance(); } }, EBharatButtonStyle::Primary), 1.f),
			FBharatItem(UI.Button(BharatText::Get(TEXT("Downed.Hospital")), [this, Injuries]()
			{
				UBharatInjuryComponent* Each = Injuries();
				if (Each && Each->CanChooseHospital())
				{
					Each->ServerChooseHospital();
				}
				else
				{
					Say(BharatText::Get(TEXT("Downed.HospitalWait")), 4.0);
				}
			}), 1.f) }) }, 10.f), EBharatUIColour::Panel, 14.f, FMargin(18.f), EBharatUIColour::Siren, 2.f), 380.f);
}

void UBharatHud::BuildControls(const FBharatUI& UI, UCanvasPanel* Panel)
{
	const FBharatClientPrefs& Prefs = GetPrefs();
	const bool bInVehicle = GetVehicle() != nullptr;
	const bool bDriving = GetDrivenVehicle() != nullptr;
	const UBharatCombatComponent* Combat = UBharatCombatComponent::Get(GetBharatCharacter());
	const bool bDrawn = Combat && Combat->IsDrawn();
	for (const FBharatHudControl& Control : FBharatHudControl::Layout(bInVehicle, Prefs))
	{
		const FName Id = Control.Id;
		const bool bHidden = (bInVehicle && !bDriving && Id != TEXT("exit")) || (Id == TEXT("aim") && !bDrawn)
			|| (Id == TEXT("throttle") && Prefs.bOneThumbDriving) || (Id == TEXT("chat") && !Prefs.bQuickPhrases);
		if (!bHidden)
		{
			UBharatButton* Button = UI.HoldButton(BharatText::Get(TEXT("Hud.Control.") + Id.ToString()), [this, Id](bool bDown) { PressControl(Id, bDown); }, Control.Size,
				Id == TEXT("throttle") ? EBharatButtonStyle::HudSolid : EBharatButtonStyle::Hud);
			FBharatUI::Place(Panel, Button, Control.Anchor, FVector2D(0.5, 0.5), Control.Centre, FVector2D::ZeroVector, 4);
		}
	}

	// The context button names what it does: Enter, Talk, Buy. The inner arc is health and the outer one armour.
	ContextText = UI.Text(FText::GetEmpty(), 14.f, EBharatUIColour::Paper, true);
	UWidget* Arc = UI.Canvas(FVector2D(30.0, 30.0), [this](FBharatPainter& P)
	{
		const ABharatCharacter* Character = GetBharatCharacter();
		if (!Character)
		{
			return;
		}
		const float Health = FMath::Clamp(Character->GetHealth() / FMath::Max(1.f, Character->GetMaxHealth()), 0.f, 1.f);
		const FVector2f Centre = P.Size() * 0.5f;
		P.Ring(Centre, 9.f, UBharatUIStyle::Colour(EBharatUIColour::Line), 3.f);
		P.NextLayer();
		P.Ring(Centre, 9.f, UBharatUIStyle::Colour(Health < 0.35f ? EBharatUIColour::Siren : EBharatUIColour::Paper), 3.f, 0.f, Health);
		const UBharatCombatComponent* Armed = UBharatCombatComponent::Get(Character);
		if (Armed && Armed->IsArmourWorn())
		{
			P.Ring(Centre, 13.5f, UBharatUIStyle::Colour(EBharatUIColour::PoliceBlue), 2.f, 0.f, FMath::Clamp(static_cast<float>(Armed->GetArmourDurability() / 100.0), 0.05f, 1.f));
		}
	});
	UBharatButton* Context = UI.Tappable(UI.Row({ Arc, FBharatItem(ContextText.Get(), 0.f, HAlign_Left, VAlign_Center) }, 8.f), [this]() { PressContext(); }, EBharatButtonStyle::Hud, FMargin(10.f, 7.f), 22.f);
	Context->SetTouchMethod(EButtonTouchMethod::Down);
	ContextBox = Context;
	const FVector2D Corner(Prefs.bLeftHanded ? 0.0 : 1.0, 1.0);
	const double Side = Prefs.bLeftHanded ? 1.0 : -1.0;
	FBharatUI::Place(Panel, Context, Corner, FVector2D(Corner.X, 0.5), FVector2D(Side * 166.0, -112.0) * Prefs.ControlScale + Prefs.ControlOffsets.FindRef(TEXT("context")), FVector2D::ZeroVector, 4);

	if (!bInVehicle && bDrawn)
	{
		AmmoText = UI.Hud(FText::GetEmpty(), 14.f, EBharatUIColour::Paper, true);
		UBharatButton* Reload = UI.Tappable(AmmoText, [this]()
		{
			if (UBharatCombatComponent* Each = UBharatCombatComponent::Get(GetBharatCharacter()))
			{
				Each->ServerReload();
			}
		}, EBharatButtonStyle::Hud, FMargin(12.f, 8.f), 18.f);
		FBharatUI::Place(Panel, Reload, Corner, FVector2D(0.5, 0.5), FVector2D(Side * 83.0, -178.0) * Prefs.ControlScale, FVector2D::ZeroVector, 4);
	}
}

void UBharatHud::DrawCues(FBharatPainter& P) const
{
	const APlayerController* Controller = GetOwningPlayer();
	const AActor* View = Controller ? Controller->GetViewTarget() : nullptr;
	if (!View)
	{
		return;
	}
	const FVector2f Centre = P.Size() * 0.5f;
	const double Now = FPlatformTime::Seconds();
	for (const FSoundCue& Cue : SoundCues)
	{
		if (Cue.Until <= Now)
		{
			continue;
		}
		const float Bearing = FMath::DegreesToRadians(static_cast<float>((Cue.Location - View->GetActorLocation()).Rotation().Yaw - Controller->GetControlRotation().Yaw));
		const FVector2f Way(FMath::Sin(Bearing), -FMath::Cos(Bearing));
		const FVector2f At = Centre + Way * FVector2f(150.f, 110.f);
		const FVector2f Across(-Way.Y, Way.X);
		const FLinearColor Colour = UBharatUIStyle::Colour(EBharatUIColour::Saffron).CopyWithNewOpacity(FMath::Clamp(static_cast<float>(Cue.Until - Now), 0.f, 1.f));
		P.Fill({ At + Way * 12.f, At + Across * 8.f, At - Across * 8.f }, Colour);
		P.Text(Cue.Label, At - Way * 14.f, UBharatUIStyle::Label(12.f, true), Colour, true);
	}
}

void UBharatHud::DrawStars(FBharatPainter& P) const
{
	const UBharatWantedComponent* Wanted = UBharatWantedComponent::Get(GetBharatCharacter());
	const int32 Level = Wanted ? Wanted->GetFirLevel() : 0;
	if (Level <= 0)
	{
		return;
	}
	// One slow pulse a second, far below the three flashes a second that can harm photosensitive players.
	const float Phase = static_cast<float>(FMath::Fmod(FPlatformTime::Seconds(), 1.0)) * UE_TWO_PI;
	const float Pulse = Wanted->IsPoliceNearby() ? 0.65f + 0.35f * FMath::Cos(Phase) : 1.f;
	const int32 Most = FMath::Max(1, UBharatSettings::Get()->MaxFirLevel);
	for (int32 Index = 0; Index < Most; ++Index)
	{
		const FVector2f Centre(P.Size().X * (Index + 0.5f) / Most, P.Size().Y * 0.5f);
		const bool bOn = Index < Level;
		P.Shape(EBharatShape::Star, Centre, bOn ? 10.f : 5.f, UBharatUIStyle::Colour(bOn ? EBharatUIColour::Siren : EBharatUIColour::Faint).CopyWithNewOpacity(bOn ? Pulse : 0.7f));
	}
}

UWidget* UBharatHud::Build(const FBharatUI& UI)
{
	BuiltSignature = Signature();
	ShownBanner = 0;
	// Parts that only some modes have must not point at the last mode's widgets.
	SpeedText = nullptr;
	AmmoText = nullptr;
	DownedText = nullptr;
	ContextText = nullptr;
	ContextBox = nullptr;
	const ABharatCharacter* Character = GetBharatCharacter();
	const bool bDowned = Character && Character->IsDowned();
	UCanvasPanel* Panel = UI.Panel();

	if (!bDowned)
	{
		BuildThumbAreas(UI, Panel);
		BuildControls(UI, Panel);
		if (GetVehicle())
		{
			FBharatUI::Place(Panel, BuildStrip(UI), FVector2D(0.5, 1), FVector2D(0.5, 1), FVector2D(-40, -70), FVector2D::ZeroVector, 3);
		}
	}
	else
	{
		FBharatUI::Place(Panel, BuildDowned(UI), FVector2D(0.5, 0.5), FVector2D(0.5, 0.5), FVector2D::ZeroVector, FVector2D::ZeroVector, 6);
	}

	FBharatUI::Place(Panel, BuildTopLeft(UI), FVector2D(0, 0), FVector2D(0, 0), FVector2D(14, 12), FVector2D::ZeroVector, 3);
	FBharatUI::Place(Panel, BuildTopRight(UI), FVector2D(1, 0), FVector2D(1, 0), FVector2D(-14, 12), FVector2D::ZeroVector, 3);
	Stars = UI.Canvas(FVector2D(4 * 24.0, 24.0), [this](FBharatPainter& P) { DrawStars(P); });
	FBharatUI::Place(Panel, Stars, FVector2D(0.5, 0), FVector2D(0.5, 0), FVector2D(0, 12), FVector2D::ZeroVector, 3);
	BannerSlot = UI.Box(nullptr, EBharatUIColour::Clear, 0.f, FMargin(0.f));
	FBharatUI::Place(Panel, UI.Sized(BannerSlot, 270.f), FVector2D(1, 0), FVector2D(1, 0), FVector2D(-14, 64), FVector2D::ZeroVector, 5);

	UBharatCanvas* Body = UI.Canvas(FVector2D(44.0, 86.0), [this](FBharatPainter& P)
	{
		const ABharatCharacter* Each = GetBharatCharacter();
		if (Each && Each->GetInjuries())
		{
			DrawBody(P, Each->GetInjuries()->GetBodyParts(), EBharatUIColour::Paper);
		}
	});
	InjuryText = UI.Small(FText::GetEmpty(), EBharatUIColour::Siren, true);
	InjuryText->SetAutoWrapText(false);
	BodyBox = UI.Box(UI.Column({ FBharatItem(UI.Sized(Body, 44.f, 86.f), 0.f, HAlign_Left), InjuryText.Get() }, 4.f), EBharatUIColour::HudShade, 10.f, FMargin(8.f));
	FBharatUI::Place(Panel, BodyBox, FVector2D(0, 0), FVector2D(0, 0), FVector2D(14, 116), FVector2D::ZeroVector, 2);

	SubtitleText = UI.Para(FText::GetEmpty(), EBharatUIColour::Paper, 16.f);
	SubtitleText->SetJustification(ETextJustify::Center);
	SubtitleBox = UI.Sized(UI.Box(SubtitleText, EBharatUIColour::HudShade, 8.f, FMargin(12.f, 6.f)), 440.f);
	FBharatUI::Place(Panel, SubtitleBox, FVector2D(0.5, 1), FVector2D(0.5, 1), FVector2D(-20, -136), FVector2D::ZeroVector, 5);

	Cues = UI.Canvas(FVector2D(100.0, 100.0), [this](FBharatPainter& P) { DrawCues(P); });
	FBharatUI::PlaceFull(Panel, Cues, 1);

	UpdateTexts();
	return Panel;
}

FText UBharatHud::PartName(EBharatBodyPart Part)
{
	static const TCHAR* const PartKeys[] = { TEXT("Body.Head"), TEXT("Body.Torso"), TEXT("Body.LeftArm"), TEXT("Body.RightArm"), TEXT("Body.LeftLeg"), TEXT("Body.RightLeg") };
	return BharatText::Get(PartKeys[FMath::Clamp(static_cast<int32>(Part), 0, 5)]);
}

FText UBharatHud::DescribeInjury(const TArray<FBharatBodyPartState>& Parts, EBharatBodyPart& OutPart)
{
	const FBharatBodyPartState* Worst = nullptr;
	int32 WorstRank = 0;
	for (const FBharatBodyPartState& Part : Parts)
	{
		const int32 Rank = Part.Bleeding == EBharatBleedSeverity::Severe ? 5 : Part.bHeadInjury ? 4 : Part.Bleeding != EBharatBleedSeverity::None ? 3 : Part.bFractured ? 2 : Part.bBandaged ? 1 : 0;
		if (Rank > WorstRank)
		{
			WorstRank = Rank;
			Worst = &Part;
		}
	}
	if (!Worst)
	{
		return FText::GetEmpty();
	}
	OutPart = Worst->Part;
	static const TCHAR* const StateKeys[] = { TEXT("Body.Fine"), TEXT("Body.Bandaged"), TEXT("Body.Fracture"), TEXT("Body.Bleeding"), TEXT("Body.HeadInjury"), TEXT("Body.SevereBleeding") };
	return BharatText::Format(TEXT("Body.PartState"), PartName(Worst->Part), BharatText::Get(StateKeys[WorstRank]));
}

void UBharatHud::DrawBody(FBharatPainter& P, const TArray<FBharatBodyPartState>& Parts, EBharatUIColour Healthy)
{
	// Drawn on the mockup's 44 x 86 grid, then scaled to the widget.
	const float Scale = FMath::Min(P.Size().X / 44.f, P.Size().Y / 86.f);
	struct FPlace
	{
		EBharatBodyPart Part;
		FVector2f Min;
		FVector2f Max;
		float Radius;
	};
	static const FPlace Places[] = {
		{ EBharatBodyPart::Head, FVector2f(15.f, 2.f), FVector2f(29.f, 16.f), 7.f },
		{ EBharatBodyPart::Torso, FVector2f(14.f, 18.f), FVector2f(30.f, 46.f), 5.f },
		{ EBharatBodyPart::LeftArm, FVector2f(4.f, 20.f), FVector2f(11.f, 44.f), 3.f },
		{ EBharatBodyPart::RightArm, FVector2f(33.f, 20.f), FVector2f(40.f, 44.f), 3.f },
		{ EBharatBodyPart::LeftLeg, FVector2f(14.f, 48.f), FVector2f(21.f, 82.f), 3.f },
		{ EBharatBodyPart::RightLeg, FVector2f(23.f, 48.f), FVector2f(30.f, 82.f), 3.f } };
	const float Stroke = FMath::Max(1.f, Scale * 0.7f);
	// First the parts, then the signs for breaks and bandages above them, so colour is not the only clue.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (const FPlace& Place : Places)
		{
			const FBharatBodyPartState* State = Parts.FindByPredicate([&Place](const FBharatBodyPartState& Each) { return Each.Part == Place.Part; });
			const FVector2f Min = Place.Min * Scale;
			const FVector2f Max = Place.Max * Scale;
			const float Middle = (Min.Y + Max.Y) * 0.5f;
			const bool bBleeding = State && State->Bleeding != EBharatBleedSeverity::None;
			const bool bBroken = State && (State->bFractured || State->bHeadInjury);
			if (Pass == 0)
			{
				const bool bHurt = bBleeding || bBroken;
				const EBharatUIColour Colour = bBleeding ? EBharatUIColour::Siren : bBroken ? EBharatUIColour::Saffron : Healthy;
				P.Box(Min, Max, Place.Radius * Scale, UBharatUIStyle::Colour(Colour), bHurt ? 0.f : 1.5f * Stroke);
			}
			else if (bBroken)
			{
				P.Line({ FVector2f(Min.X, Middle + 4.f * Scale), FVector2f(Max.X, Middle - 4.f * Scale) }, UBharatUIStyle::Colour(EBharatUIColour::Ink), 2.f * Stroke);
			}
			else if (State && State->bBandaged)
			{
				P.Box(FVector2f(Min.X, Middle - 3.f * Scale), FVector2f(Max.X, Middle + 3.f * Scale), 0.f, UBharatUIStyle::Colour(EBharatUIColour::Paper));
			}
		}
		P.NextLayer();
	}
}

void UBharatHud::UpdateTexts()
{
	const UWorld* World = GetWorld();
	const ABharatCharacter* Character = GetBharatCharacter();
	const APlayerController* Controller = GetOwningPlayer();
	const AActor* View = Controller ? Controller->GetViewTarget() : nullptr;
	const bool bQuiet = ShowsQuietParts();
	const bool bLive = World && World->IsGameWorld();
	SetShown(InfoBox, bQuiet);
	SetShown(MoneyText, bQuiet);
	const UBharatTimeSubsystem* Time = bLive ? World->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
	if (bLive)
	{
		const UBharatZoneSubsystem* Zones = World->GetSubsystem<UBharatZoneSubsystem>();
		const UBharatWeatherSubsystem* Weather = World->GetSubsystem<UBharatWeatherSubsystem>();
		UBharatMapSubsystem* Map = World->GetSubsystem<UBharatMapSubsystem>();
		if (ZoneText && Zones)
		{
			ZoneText->SetText(Zones->GetZoneDisplayName(Zones->GetLocalZone()));
		}
		if (TimeText && Time && Weather)
		{
			TimeText->SetText(BharatText::Format(TEXT("Hud.TimeWeather"), Time->GetHudDateTimeText(), Weather->GetWeatherText(), FMath::RoundToInt(Weather->GetTemperatureC())));
		}
		if (Map && View)
		{
			Map->Update(FVector2D(View->GetActorLocation()), MiniMapSize * 0.5f * MiniMapCmPerUnit);
			Map->UpdateRoute(View->GetActorLocation());
		}
	}
	const UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>();
	if (Economy && MoneyText)
	{
		MoneyText->SetText(BharatText::Format(TEXT("Hud.Money"), BharatText::Rupees(Economy->GetWallet().Cash), BharatText::Gold(Economy->GetWallet().Gold)));
	}
	if (UnreadText)
	{
		const UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(Controller);
		const int32 Unread = Phone ? Phone->GetUnreadCount(NAME_None) : 0;
		UnreadText->SetText(Unread > 0 ? FText::AsNumber(FMath::Min(Unread, 99)) : FText::GetEmpty());
	}
	UpdateStrip();

	const UBharatInjuryComponent* Injuries = Character ? Character->GetInjuries() : nullptr;
	EBharatBodyPart Part = EBharatBodyPart::Torso;
	const FText Injury = Injuries ? DescribeInjury(Injuries->GetBodyParts(), Part) : FText::GetEmpty();
	SetShown(BodyBox, !Injury.IsEmpty());
	if (InjuryText)
	{
		InjuryText->SetText(Injury);
	}
	if (DownedText && Injuries)
	{
		DownedText->SetText(Injuries->IsAmbulanceOnTheWay()
			? BharatText::Format(TEXT("Downed.AmbulanceComing"), Injuries->GetAmbulanceSecondsLeft())
			: BharatText::Format(TEXT("Downed.TimeLeft"), Injuries->GetDownedSecondsLeft()));
	}
	if (ContextBox && ContextText)
	{
		FText Label;
		if (!FindInteractable(Label) && Injuries && Injuries->IsBleeding())
		{
			Label = BharatText::Get(TEXT("Hud.UseFirstAid"));
		}
		ContextBox->SetVisibility(Label.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		ContextText->SetText(Label);
	}
	const UBharatCombatComponent* Combat = UBharatCombatComponent::Get(Character);
	if (Combat && AmmoText)
	{
		AmmoText->SetText(Combat->IsReloading() ? BharatText::Get(TEXT("Hud.Reloading")) : BharatText::Format(TEXT("Hud.Ammo"), Combat->GetAmmoInMagazine(), Combat->GetReserveAmmo()));
	}

	const UBharatJobComponent* Job = UBharatJobComponent::Get(Character);
	const bool bTask = Job && !Job->GetActiveJob().IsNone() && !Job->GetTaskState().Instruction.IsEmpty();
	SetShown(TaskBox, bTask);
	if (bTask && TaskText)
	{
		const FBharatJobTaskState& Task = Job->GetTaskState();
		const FText Distance = BharatText::Format(TEXT("Common.Metres"), FMath::RoundToInt(Task.DistanceM));
		if (Task.DeadlineUnix > 0 && Time)
		{
			const int64 Left = FMath::Max<int64>(0, Task.DeadlineUnix - Time->GetServerUnixSeconds());
			TaskText->SetText(BharatText::Format(TEXT("Hud.TaskTimed"), Task.Instruction, Distance, FText::FromString(FString::Printf(TEXT("%lld:%02lld"), Left / 60, Left % 60))));
		}
		else
		{
			TaskText->SetText(BharatText::Format(TEXT("Hud.Task"), Task.Instruction, Distance));
		}
	}

	const bool bSpeaking = FPlatformTime::Seconds() < SubtitleUntil;
	SetShown(SubtitleBox, bSpeaking);
	if (bSpeaking && SubtitleText)
	{
		SubtitleText->SetText(Subtitle);
	}
}

void UBharatHud::UpdateStrip()
{
	const ABharatVehiclePawn* Vehicle = GetVehicle();
	const ABharatCharacter* Character = GetBharatCharacter();
	if (!Vehicle || !Character || !SpeedText)
	{
		return;
	}
	SpeedText->SetText(FText::AsNumber(FMath::RoundToInt(FMath::Abs(Vehicle->GetSpeedKmh()))));
	const int32 Gear = Vehicle->GetGear();
	GearText->SetText(Gear > 0 ? FText::AsNumber(Gear) : BharatText::Get(Gear < 0 ? TEXT("Hud.Reverse") : TEXT("Hud.Neutral")));
	const FBharatVehicleRow* Row = Vehicle->GetRow();
	const float Fuel = Vehicle->GetFuelLitres();
	const bool bReserve = Row && Row->TankL > 0.f && Fuel < Row->TankL * 0.15f;
	FuelText->SetText(BharatText::Format(bReserve ? TEXT("Hud.FuelReserve") : TEXT("Hud.FuelAmount"), FText::FromString(FString::Printf(TEXT("%.1f"), Fuel))));
	FuelText->SetColorAndOpacity(FSlateColor(UBharatUIStyle::Colour(bReserve ? EBharatUIColour::Saffron : EBharatUIColour::Paper)));
	const bool bBike = Row && Row->bHelmetRequired;
	const bool bSafe = bBike ? Character->IsWearingHelmet() : Character->IsWearingSeatbelt();
	HelmetText->SetText(BharatText::Get(bBike ? (bSafe ? TEXT("Hud.HelmetOn") : TEXT("Hud.HelmetOff")) : (bSafe ? TEXT("Hud.BeltOn") : TEXT("Hud.BeltOff"))));
	HelmetText->SetColorAndOpacity(FSlateColor(UBharatUIStyle::Colour(bSafe ? EBharatUIColour::Teal : EBharatUIColour::Siren)));
	const int32 Riders = Vehicle->GetPassengers().Num();
	PillionText->SetText(Vehicle->IsBrokenDown() ? BharatText::Get(TEXT("Hud.BrokenDown")) : Riders > 0 ? BharatText::Format(TEXT("Hud.Passengers"), Riders) : BharatText::Get(TEXT("Hud.NoPassengers")));
}
