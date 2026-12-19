// See DabdabaHud.h. Input from the controls is in DabdabaHudInput.cpp.

#include "UI/DabdabaHud.h"

#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaInjuryComponent.h"
#include "Combat/DabdabaCombatComponent.h"
#include "Core/DabdabaSettings.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Engine/World.h"
#include "Jobs/DabdabaJobComponent.h"
#include "Law/DabdabaWantedComponent.h"
#include "Net/DabdabaPlayerController.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "Social/DabdabaVoiceSubsystem.h"
#include "Story/DabdabaStoryComponent.h"
#include "UI/DabdabaClientSettings.h"
#include "UI/DabdabaMapSubsystem.h"
#include "UI/DabdabaUIManager.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "World/DabdabaWeatherSubsystem.h"
#include "World/DabdabaZoneSubsystem.h"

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

const TArray<FDabdabaHudControl>& FDabdabaHudControl::Defaults(bool bVehicle)
{
	static const FVector2D Corner(1.0, 1.0);
	static const TArray<FDabdabaHudControl> Foot = {
		{ TEXT("run"), Corner, FVector2D(-118, -48), 60.f },
		{ TEXT("jump"), Corner, FVector2D(-48, -48), 60.f },
		{ TEXT("attack"), Corner, FVector2D(-48, -118), 60.f },
		{ TEXT("aim"), Corner, FVector2D(-118, -118), 60.f },
		{ TEXT("weapon"), Corner, FVector2D(-181, -40), 46.f },
		{ TEXT("emote"), Corner, FVector2D(-235, -40), 46.f },
		{ TEXT("chat"), Corner, FVector2D(-289, -40), 46.f } };
	static const TArray<FDabdabaHudControl> Vehicle = {
		{ TEXT("horn"), Corner, FVector2D(-118, -118), 60.f },
		{ TEXT("throttle"), Corner, FVector2D(-48, -118), 60.f },
		{ TEXT("gear_up"), Corner, FVector2D(-118, -48), 60.f },
		{ TEXT("brake"), Corner, FVector2D(-48, -48), 60.f },
		{ TEXT("exit"), Corner, FVector2D(-181, -40), 46.f },
		{ TEXT("indicator"), Corner, FVector2D(-235, -40), 46.f },
		{ TEXT("gear_down"), Corner, FVector2D(-289, -40), 46.f } };
	return bVehicle ? Vehicle : Foot;
}

TArray<FDabdabaHudControl> FDabdabaHudControl::Layout(bool bVehicle, const FDabdabaClientPrefs& Prefs)
{
	TArray<FDabdabaHudControl> Controls = Defaults(bVehicle);
	for (FDabdabaHudControl& Control : Controls)
	{
		const FName Slot = Control.Id;
		const FName* Swapped = Prefs.ControlSwaps.Find(Slot);
		if (Swapped && Defaults(bVehicle).ContainsByPredicate([Swapped](const FDabdabaHudControl& Each) { return Each.Id == *Swapped; }))
		{
			Control.Id = *Swapped;
		}
		Control.Centre = Control.Centre * Prefs.ControlScale + Prefs.ControlOffsets.FindRef(Slot);
		// A touch target never goes below 44 units, whatever the chosen size.
		Control.Size = FMath::Max(Control.Size * Prefs.ControlScale, UDabdabaUIStyle::MinTouch);
		if (Prefs.bLeftHanded)
		{
			Control.Anchor.X = 1.0 - Control.Anchor.X;
			Control.Centre.X = -Control.Centre.X;
		}
	}
	return Controls;
}

const FDabdabaClientPrefs& UDabdabaHud::GetPrefs() const
{
	static const FDabdabaClientPrefs Fallback;
	const UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>();
	return Settings ? Settings->GetPrefs() : Fallback;
}

void UDabdabaHud::OnShown()
{
	if (UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>())
	{
		Settings->OnPrefsChanged.AddUniqueDynamic(this, &UDabdabaHud::HandlePrefs);
	}
	Reveal();
}

void UDabdabaHud::OnClosed()
{
	if (UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>())
	{
		Settings->OnPrefsChanged.RemoveAll(this);
	}
	if (ADabdabaVehiclePawn* Vehicle = LastDriven.Get())
	{
		Vehicle->SetThrottleInput(0.f);
		Vehicle->SetSteeringInput(0.f);
	}
}

void UDabdabaHud::HandlePrefs()
{
	Redraw();
}

void UDabdabaHud::Say(const FText& Words, double Seconds)
{
	Subtitle = Words;
	SubtitleUntil = FPlatformTime::Seconds() + Seconds;
}

ADabdabaVehiclePawn* UDabdabaHud::GetVehicle() const
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	return Character ? Cast<ADabdabaVehiclePawn>(Character->GetCurrentVehicle()) : nullptr;
}

ADabdabaVehiclePawn* UDabdabaHud::GetDrivenVehicle() const
{
	ADabdabaVehiclePawn* Vehicle = GetVehicle();
	return Vehicle && Vehicle->GetDriver() == GetDabdabaCharacter() ? Vehicle : nullptr;
}

uint32 UDabdabaHud::Signature() const
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(Character);
	return 1u | (GetVehicle() ? 2u : 0u) | (GetDrivenVehicle() ? 4u : 0u) | (Character && Character->IsDowned() ? 8u : 0u) | (Combat && Combat->IsDrawn() ? 16u : 0u);
}

bool UDabdabaHud::ShowsQuietParts() const
{
	const UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(GetDabdabaCharacter());
	return !GetPrefs().bImmersive || FPlatformTime::Seconds() < RevealUntil || (Wanted && Wanted->GetFirLevel() > 0);
}

UWidget* UDabdabaHud::BuildTopLeft(const FDabdabaUI& UI)
{
	MiniMap = UI.Canvas(FVector2D(MiniMapSize, MiniMapSize), [this](FDabdabaPainter& P)
	{
		const FVector2f Centre = P.Size() * 0.5f;
		const float Radius = FMath::Min(Centre.X, Centre.Y) - 1.f;
		P.Circle(Centre, Radius, UDabdabaUIStyle::Colour(EDabdabaUIColour::HudShade));
		P.NextLayer();
		const APlayerController* Controller = GetOwningPlayer();
		const AActor* View = Controller ? Controller->GetViewTarget() : nullptr;
		const UWorld* World = GetWorld();
		const UDabdabaMapSubsystem* Map = World ? World->GetSubsystem<UDabdabaMapSubsystem>() : nullptr;
		if (Map && View)
		{
			FDabdabaMapView Window;
			Window.CentreCm = FVector2D(View->GetActorLocation());
			Window.CmPerUnit = MiniMapCmPerUnit;
			Window.ClipRadius = Radius;
			Map->Draw(P, Window, false);
			P.NextLayer();
			P.PlayerArrow(Centre, static_cast<float>(View->GetActorRotation().Yaw), 8.f, UDabdabaUIStyle::Colour(EDabdabaUIColour::Paper));
		}
		P.Ring(Centre, Radius, UDabdabaUIStyle::Colour(EDabdabaUIColour::Paper).CopyWithNewOpacity(0.6f), 1.f);
	});
	UDabdabaButton* MapButton = UI.Tappable(UI.Sized(MiniMap, MiniMapSize, MiniMapSize), [this]()
	{
		if (UDabdabaUIManager* Manager = GetManager())
		{
			Manager->OpenApp(DabdabaPhoneApps::Map, FString());
		}
	}, EDabdabaButtonStyle::Bare, FMargin(0.f), MiniMapSize * 0.5f);
	ZoneText = UI.Hud(FText::GetEmpty(), 14.f, EDabdabaUIColour::Paper, true);
	TimeText = UI.Hud(FText::GetEmpty(), 12.f);
	TaskText = UI.Hud(FText::GetEmpty(), 13.f, EDabdabaUIColour::Paper, true);
	TaskText->SetAutoWrapText(true);
	TaskBox = UI.Sized(UI.Box(UI.Row({ FDabdabaItem(UI.Icon(EDabdabaShape::Star, EDabdabaUIColour::Saffron, 12.f), 0.f, HAlign_Center, VAlign_Center), FDabdabaItem(TaskText.Get(), 1.f) }, 6.f), EDabdabaUIColour::HudShade, 8.f, FMargin(8.f, 4.f)), 240.f);
	UVerticalBox* Info = UI.Column({ ZoneText.Get(), TimeText.Get() }, 0.f);
	InfoBox = Info;
	// The map credit stays even in immersive mode, because the minimap does.
	return UI.Row({ MapButton, FDabdabaItem(UI.Column({ Info, UI.Hud(DabdabaText::MapCredit(), 12.f, EDabdabaUIColour::Muted), TaskBox.Get() }, 2.f), 0.f, HAlign_Left, VAlign_Top) }, 10.f);
}

UWidget* UDabdabaHud::BuildTopRight(const FDabdabaUI& UI)
{
	MoneyText = UI.Hud(FText::GetEmpty(), 13.f, EDabdabaUIColour::Paper, true);
	UnreadText = UI.Hud(FText::GetEmpty(), 12.f, EDabdabaUIColour::Saffron, true);
	UWidget* Voice = UI.Canvas(FVector2D(20.0, 20.0), [this](FDabdabaPainter& P)
	{
		const UDabdabaVoiceSubsystem* VoiceChat = Sub<UDabdabaVoiceSubsystem>();
		const bool bReady = VoiceChat && VoiceChat->GetStatus() == EDabdabaVoiceStatus::Available;
		const EDabdabaUIColour Colour = !bReady ? EDabdabaUIColour::Faint : (VoiceChat->IsTalking() ? EDabdabaUIColour::Teal : EDabdabaUIColour::Paper);
		P.Shape(bReady ? EDabdabaShape::Mic : EDabdabaShape::MicOff, P.Size() * 0.5f, P.Size().Y * 0.45f, UDabdabaUIStyle::Colour(Colour));
	});
	UDabdabaButton* VoiceButton = UI.HoldButton(FText::GetEmpty(), [this](bool bDown)
	{
		UDabdabaVoiceSubsystem* VoiceChat = Sub<UDabdabaVoiceSubsystem>();
		if (VoiceChat && VoiceChat->GetStatus() == EDabdabaVoiceStatus::Available)
		{
			VoiceChat->SetPushToTalkHeld(bDown);
		}
		else if (VoiceChat && bDown)
		{
			// A plain reason beats a dead button: voice is only for players verified as 18 or over (D-807).
			Say(DabdabaText::Get(UDabdabaVoiceSubsystem::GetStatusKey(VoiceChat->GetStatus())), 5.0);
		}
	}, UDabdabaUIStyle::MinTouch);
	UWidget* PhoneButton = UI.IconButton(EDabdabaShape::Phone, [this]()
	{
		Reveal();
		if (UDabdabaUIManager* Manager = GetManager())
		{
			Manager->OpenPhone();
		}
	}, EDabdabaButtonStyle::Hud, UDabdabaUIStyle::MinTouch, 10.f);
	return UI.Row({ FDabdabaItem(MoneyText.Get(), 0.f, HAlign_Right, VAlign_Center),
		UI.Stack({ VoiceButton, FDabdabaItem(Voice, 0.f, HAlign_Center, VAlign_Center) }),
		UI.Stack({ PhoneButton, FDabdabaItem(UnreadText.Get(), 0.f, HAlign_Right, VAlign_Top) }) });
}

UWidget* UDabdabaHud::BuildStrip(const FDabdabaUI& UI)
{
	SpeedText = UI.Heading(FText::GetEmpty(), 30.f);
	GearText = UI.Heading(FText::GetEmpty(), 30.f);
	FuelText = UI.Heading(FText::GetEmpty(), 30.f);
	HelmetText = UI.Hud(FText::GetEmpty(), 12.f, EDabdabaUIColour::Teal, true);
	PillionText = UI.Hud(FText::GetEmpty(), 12.f);
	auto Dial = [&UI](UTextBlock* Value, const TCHAR* Key)
	{
		return UI.Column({ FDabdabaItem(Value, 0.f, HAlign_Center), FDabdabaItem(UI.Hud(DabdabaText::Get(Key), 12.f), 0.f, HAlign_Center) }, 0.f);
	};
	UWidget* Belt = UI.Tappable(UI.Column({ FDabdabaItem(HelmetText.Get(), 0.f, HAlign_Center), FDabdabaItem(PillionText.Get(), 0.f, HAlign_Center) }, 2.f), [this]()
	{
		if (ADabdabaCharacter* Character = GetDabdabaCharacter())
		{
			Character->ServerSetSeatbelt(!Character->IsWearingSeatbelt());
		}
	}, EDabdabaButtonStyle::Bare, FMargin(2.f));
	return UI.Box(UI.Row({ Dial(SpeedText, TEXT("Hud.Kmh")), Dial(GearText, TEXT("Hud.Gear")), Dial(FuelText, TEXT("Hud.Fuel")), FDabdabaItem(Belt, 0.f, HAlign_Center, VAlign_Center) }, 14.f),
		EDabdabaUIColour::HudShade, 10.f, FMargin(14.f, 4.f));
}

UWidget* UDabdabaHud::BuildDowned(const FDabdabaUI& UI)
{
	DownedText = UI.Para(FText::GetEmpty(), EDabdabaUIColour::Paper);
	auto Injuries = [this]() { const ADabdabaCharacter* Character = GetDabdabaCharacter(); return Character ? Character->GetInjuries() : nullptr; };
	return UI.Sized(UI.Box(UI.Column({
		UI.Heading(DabdabaText::Get(TEXT("Downed.Title")), 30.f, EDabdabaUIColour::Siren),
		DownedText.Get(),
		UI.Row({
			FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Downed.Ambulance")), [Injuries]() { if (UDabdabaInjuryComponent* Each = Injuries()) { Each->ServerCallAmbulance(); } }, EDabdabaButtonStyle::Primary), 1.f),
			FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Downed.Hospital")), [this, Injuries]()
			{
				UDabdabaInjuryComponent* Each = Injuries();
				if (Each && Each->CanChooseHospital())
				{
					Each->ServerChooseHospital();
				}
				else
				{
					Say(DabdabaText::Get(TEXT("Downed.HospitalWait")), 4.0);
				}
			}), 1.f) }) }, 10.f), EDabdabaUIColour::Panel, 14.f, FMargin(18.f), EDabdabaUIColour::Siren, 2.f), 380.f);
}

void UDabdabaHud::BuildControls(const FDabdabaUI& UI, UCanvasPanel* Panel)
{
	const FDabdabaClientPrefs& Prefs = GetPrefs();
	const bool bInVehicle = GetVehicle() != nullptr;
	const bool bDriving = GetDrivenVehicle() != nullptr;
	const UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(GetDabdabaCharacter());
	const bool bDrawn = Combat && Combat->IsDrawn();
	for (const FDabdabaHudControl& Control : FDabdabaHudControl::Layout(bInVehicle, Prefs))
	{
		const FName Id = Control.Id;
		const bool bHidden = (bInVehicle && !bDriving && Id != TEXT("exit")) || (Id == TEXT("aim") && !bDrawn)
			|| (Id == TEXT("throttle") && Prefs.bOneThumbDriving) || (Id == TEXT("chat") && !Prefs.bQuickPhrases);
		if (!bHidden)
		{
			UDabdabaButton* Button = UI.HoldButton(DabdabaText::Get(TEXT("Hud.Control.") + Id.ToString()), [this, Id](bool bDown) { PressControl(Id, bDown); }, Control.Size,
				Id == TEXT("throttle") ? EDabdabaButtonStyle::HudSolid : EDabdabaButtonStyle::Hud);
			FDabdabaUI::Place(Panel, Button, Control.Anchor, FVector2D(0.5, 0.5), Control.Centre, FVector2D::ZeroVector, 4);
		}
	}

	// The context button names what it does: Enter, Talk, Buy. The inner arc is health and the outer one armour.
	ContextText = UI.Text(FText::GetEmpty(), 14.f, EDabdabaUIColour::Paper, true);
	UWidget* Arc = UI.Canvas(FVector2D(30.0, 30.0), [this](FDabdabaPainter& P)
	{
		const ADabdabaCharacter* Character = GetDabdabaCharacter();
		if (!Character)
		{
			return;
		}
		const float Health = FMath::Clamp(Character->GetHealth() / FMath::Max(1.f, Character->GetMaxHealth()), 0.f, 1.f);
		const FVector2f Centre = P.Size() * 0.5f;
		P.Ring(Centre, 9.f, UDabdabaUIStyle::Colour(EDabdabaUIColour::Line), 3.f);
		P.NextLayer();
		P.Ring(Centre, 9.f, UDabdabaUIStyle::Colour(Health < 0.35f ? EDabdabaUIColour::Siren : EDabdabaUIColour::Paper), 3.f, 0.f, Health);
		const UDabdabaCombatComponent* Armed = UDabdabaCombatComponent::Get(Character);
		if (Armed && Armed->IsArmourWorn())
		{
			P.Ring(Centre, 13.5f, UDabdabaUIStyle::Colour(EDabdabaUIColour::PoliceBlue), 2.f, 0.f, FMath::Clamp(static_cast<float>(Armed->GetArmourDurability() / 100.0), 0.05f, 1.f));
		}
	});
	UDabdabaButton* Context = UI.Tappable(UI.Row({ Arc, FDabdabaItem(ContextText.Get(), 0.f, HAlign_Left, VAlign_Center) }, 8.f), [this]() { PressContext(); }, EDabdabaButtonStyle::Hud, FMargin(10.f, 7.f), 22.f);
	Context->SetTouchMethod(EButtonTouchMethod::Down);
	ContextBox = Context;
	const FVector2D Corner(Prefs.bLeftHanded ? 0.0 : 1.0, 1.0);
	const double Side = Prefs.bLeftHanded ? 1.0 : -1.0;
	FDabdabaUI::Place(Panel, Context, Corner, FVector2D(Corner.X, 0.5), FVector2D(Side * 166.0, -112.0) * Prefs.ControlScale + Prefs.ControlOffsets.FindRef(TEXT("context")), FVector2D::ZeroVector, 4);

	if (!bInVehicle && bDrawn)
	{
		AmmoText = UI.Hud(FText::GetEmpty(), 14.f, EDabdabaUIColour::Paper, true);
		UDabdabaButton* Reload = UI.Tappable(AmmoText, [this]()
		{
			if (UDabdabaCombatComponent* Each = UDabdabaCombatComponent::Get(GetDabdabaCharacter()))
			{
				Each->ServerReload();
			}
		}, EDabdabaButtonStyle::Hud, FMargin(12.f, 8.f), 18.f);
		FDabdabaUI::Place(Panel, Reload, Corner, FVector2D(0.5, 0.5), FVector2D(Side * 83.0, -178.0) * Prefs.ControlScale, FVector2D::ZeroVector, 4);
	}
}

void UDabdabaHud::DrawCues(FDabdabaPainter& P) const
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
		const FLinearColor Colour = UDabdabaUIStyle::Colour(EDabdabaUIColour::Saffron).CopyWithNewOpacity(FMath::Clamp(static_cast<float>(Cue.Until - Now), 0.f, 1.f));
		P.Fill({ At + Way * 12.f, At + Across * 8.f, At - Across * 8.f }, Colour);
		P.Text(Cue.Label, At - Way * 14.f, UDabdabaUIStyle::Label(12.f, true), Colour, true);
	}
}

void UDabdabaHud::DrawStars(FDabdabaPainter& P) const
{
	const UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(GetDabdabaCharacter());
	const int32 Level = Wanted ? Wanted->GetFirLevel() : 0;
	if (Level <= 0)
	{
		return;
	}
	// One slow pulse a second, far below the three flashes a second that can harm photosensitive players.
	const float Phase = static_cast<float>(FMath::Fmod(FPlatformTime::Seconds(), 1.0)) * UE_TWO_PI;
	const float Pulse = Wanted->IsPoliceNearby() ? 0.65f + 0.35f * FMath::Cos(Phase) : 1.f;
	const int32 Most = FMath::Max(1, UDabdabaSettings::Get()->MaxFirLevel);
	for (int32 Index = 0; Index < Most; ++Index)
	{
		const FVector2f Centre(P.Size().X * (Index + 0.5f) / Most, P.Size().Y * 0.5f);
		const bool bOn = Index < Level;
		P.Shape(EDabdabaShape::Star, Centre, bOn ? 10.f : 5.f, UDabdabaUIStyle::Colour(bOn ? EDabdabaUIColour::Siren : EDabdabaUIColour::Faint).CopyWithNewOpacity(bOn ? Pulse : 0.7f));
	}
}

UWidget* UDabdabaHud::Build(const FDabdabaUI& UI)
{
	BuiltSignature = Signature();
	ShownBanner = 0;
	// Parts that only some modes have must not point at the last mode's widgets.
	SpeedText = nullptr;
	AmmoText = nullptr;
	DownedText = nullptr;
	ContextText = nullptr;
	ContextBox = nullptr;
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const bool bDowned = Character && Character->IsDowned();
	UCanvasPanel* Panel = UI.Panel();

	if (!bDowned)
	{
		BuildThumbAreas(UI, Panel);
		BuildControls(UI, Panel);
		if (GetVehicle())
		{
			FDabdabaUI::Place(Panel, BuildStrip(UI), FVector2D(0.5, 1), FVector2D(0.5, 1), FVector2D(-40, -70), FVector2D::ZeroVector, 3);
		}
	}
	else
	{
		FDabdabaUI::Place(Panel, BuildDowned(UI), FVector2D(0.5, 0.5), FVector2D(0.5, 0.5), FVector2D::ZeroVector, FVector2D::ZeroVector, 6);
	}

	FDabdabaUI::Place(Panel, BuildTopLeft(UI), FVector2D(0, 0), FVector2D(0, 0), FVector2D(14, 12), FVector2D::ZeroVector, 3);
	FDabdabaUI::Place(Panel, BuildTopRight(UI), FVector2D(1, 0), FVector2D(1, 0), FVector2D(-14, 12), FVector2D::ZeroVector, 3);
	Stars = UI.Canvas(FVector2D(4 * 24.0, 24.0), [this](FDabdabaPainter& P) { DrawStars(P); });
	FDabdabaUI::Place(Panel, Stars, FVector2D(0.5, 0), FVector2D(0.5, 0), FVector2D(0, 12), FVector2D::ZeroVector, 3);
	BannerSlot = UI.Box(nullptr, EDabdabaUIColour::Clear, 0.f, FMargin(0.f));
	FDabdabaUI::Place(Panel, UI.Sized(BannerSlot, 270.f), FVector2D(1, 0), FVector2D(1, 0), FVector2D(-14, 64), FVector2D::ZeroVector, 5);

	UDabdabaCanvas* Body = UI.Canvas(FVector2D(44.0, 86.0), [this](FDabdabaPainter& P)
	{
		const ADabdabaCharacter* Each = GetDabdabaCharacter();
		if (Each && Each->GetInjuries())
		{
			DrawBody(P, Each->GetInjuries()->GetBodyParts(), EDabdabaUIColour::Paper);
		}
	});
	InjuryText = UI.Small(FText::GetEmpty(), EDabdabaUIColour::Siren, true);
	InjuryText->SetAutoWrapText(false);
	BodyBox = UI.Box(UI.Column({ FDabdabaItem(UI.Sized(Body, 44.f, 86.f), 0.f, HAlign_Left), InjuryText.Get() }, 4.f), EDabdabaUIColour::HudShade, 10.f, FMargin(8.f));
	FDabdabaUI::Place(Panel, BodyBox, FVector2D(0, 0), FVector2D(0, 0), FVector2D(14, 116), FVector2D::ZeroVector, 2);

	SubtitleText = UI.Para(FText::GetEmpty(), EDabdabaUIColour::Paper, 16.f);
	SubtitleText->SetJustification(ETextJustify::Center);
	// A tap on a story line goes on to the next one.
	SubtitleBox = UI.Sized(UI.Tappable(UI.Box(SubtitleText, EDabdabaUIColour::HudShade, 8.f, FMargin(12.f, 6.f)), [this]()
	{
		UDabdabaStoryComponent* Story = UDabdabaStoryComponent::Get(GetOwningPlayer());
		if (Story && Story->IsSceneRunning())
		{
			SubtitleUntil = 0.0;
			Story->SkipLine();
		}
	}, EDabdabaButtonStyle::Bare, FMargin(0.f)), 440.f);
	FDabdabaUI::Place(Panel, SubtitleBox, FVector2D(0.5, 1), FVector2D(0.5, 1), FVector2D(-20, -136), FVector2D::ZeroVector, 5);

	Cues = UI.Canvas(FVector2D(100.0, 100.0), [this](FDabdabaPainter& P) { DrawCues(P); });
	FDabdabaUI::PlaceFull(Panel, Cues, 1);

	UpdateTexts();
	return Panel;
}

FText UDabdabaHud::PartName(EDabdabaBodyPart Part)
{
	static const TCHAR* const PartKeys[] = { TEXT("Body.Head"), TEXT("Body.Torso"), TEXT("Body.LeftArm"), TEXT("Body.RightArm"), TEXT("Body.LeftLeg"), TEXT("Body.RightLeg") };
	return DabdabaText::Get(PartKeys[FMath::Clamp(static_cast<int32>(Part), 0, 5)]);
}

FText UDabdabaHud::DescribeInjury(const TArray<FDabdabaBodyPartState>& Parts, EDabdabaBodyPart& OutPart)
{
	const FDabdabaBodyPartState* Worst = nullptr;
	int32 WorstRank = 0;
	for (const FDabdabaBodyPartState& Part : Parts)
	{
		const int32 Rank = Part.Bleeding == EDabdabaBleedSeverity::Severe ? 5 : Part.bHeadInjury ? 4 : Part.Bleeding != EDabdabaBleedSeverity::None ? 3 : Part.bFractured ? 2 : Part.bBandaged ? 1 : 0;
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
	return DabdabaText::Format(TEXT("Body.PartState"), PartName(Worst->Part), DabdabaText::Get(StateKeys[WorstRank]));
}

void UDabdabaHud::DrawBody(FDabdabaPainter& P, const TArray<FDabdabaBodyPartState>& Parts, EDabdabaUIColour Healthy)
{
	// Drawn on the mockup's 44 x 86 grid, then scaled to the widget.
	const float Scale = FMath::Min(P.Size().X / 44.f, P.Size().Y / 86.f);
	struct FPlace
	{
		EDabdabaBodyPart Part;
		FVector2f Min;
		FVector2f Max;
		float Radius;
	};
	static const FPlace Places[] = {
		{ EDabdabaBodyPart::Head, FVector2f(15.f, 2.f), FVector2f(29.f, 16.f), 7.f },
		{ EDabdabaBodyPart::Torso, FVector2f(14.f, 18.f), FVector2f(30.f, 46.f), 5.f },
		{ EDabdabaBodyPart::LeftArm, FVector2f(4.f, 20.f), FVector2f(11.f, 44.f), 3.f },
		{ EDabdabaBodyPart::RightArm, FVector2f(33.f, 20.f), FVector2f(40.f, 44.f), 3.f },
		{ EDabdabaBodyPart::LeftLeg, FVector2f(14.f, 48.f), FVector2f(21.f, 82.f), 3.f },
		{ EDabdabaBodyPart::RightLeg, FVector2f(23.f, 48.f), FVector2f(30.f, 82.f), 3.f } };
	const float Stroke = FMath::Max(1.f, Scale * 0.7f);
	// First the parts, then the signs for breaks and bandages above them, so colour is not the only clue.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (const FPlace& Place : Places)
		{
			const FDabdabaBodyPartState* State = Parts.FindByPredicate([&Place](const FDabdabaBodyPartState& Each) { return Each.Part == Place.Part; });
			const FVector2f Min = Place.Min * Scale;
			const FVector2f Max = Place.Max * Scale;
			const float Middle = (Min.Y + Max.Y) * 0.5f;
			const bool bBleeding = State && State->Bleeding != EDabdabaBleedSeverity::None;
			const bool bBroken = State && (State->bFractured || State->bHeadInjury);
			if (Pass == 0)
			{
				const bool bHurt = bBleeding || bBroken;
				const EDabdabaUIColour Colour = bBleeding ? EDabdabaUIColour::Siren : bBroken ? EDabdabaUIColour::Saffron : Healthy;
				P.Box(Min, Max, Place.Radius * Scale, UDabdabaUIStyle::Colour(Colour), bHurt ? 0.f : 1.5f * Stroke);
			}
			else if (bBroken)
			{
				P.Line({ FVector2f(Min.X, Middle + 4.f * Scale), FVector2f(Max.X, Middle - 4.f * Scale) }, UDabdabaUIStyle::Colour(EDabdabaUIColour::Ink), 2.f * Stroke);
			}
			else if (State && State->bBandaged)
			{
				P.Box(FVector2f(Min.X, Middle - 3.f * Scale), FVector2f(Max.X, Middle + 3.f * Scale), 0.f, UDabdabaUIStyle::Colour(EDabdabaUIColour::Paper));
			}
		}
		P.NextLayer();
	}
}

void UDabdabaHud::UpdateTexts()
{
	const UWorld* World = GetWorld();
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const APlayerController* Controller = GetOwningPlayer();
	const AActor* View = Controller ? Controller->GetViewTarget() : nullptr;
	const bool bQuiet = ShowsQuietParts();
	const bool bLive = World && World->IsGameWorld();
	SetShown(InfoBox, bQuiet);
	SetShown(MoneyText, bQuiet);
	const UDabdabaTimeSubsystem* Time = bLive ? World->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr;
	if (bLive)
	{
		const UDabdabaZoneSubsystem* Zones = World->GetSubsystem<UDabdabaZoneSubsystem>();
		const UDabdabaWeatherSubsystem* Weather = World->GetSubsystem<UDabdabaWeatherSubsystem>();
		UDabdabaMapSubsystem* Map = World->GetSubsystem<UDabdabaMapSubsystem>();
		if (ZoneText && Zones)
		{
			ZoneText->SetText(Zones->GetZoneDisplayName(Zones->GetLocalZone()));
		}
		if (TimeText && Time && Weather)
		{
			TimeText->SetText(DabdabaText::Format(TEXT("Hud.TimeWeather"), Time->GetHudDateTimeText(), Weather->GetWeatherText(), FMath::RoundToInt(Weather->GetTemperatureC())));
		}
		if (Map && View)
		{
			Map->Update(FVector2D(View->GetActorLocation()), MiniMapSize * 0.5f * MiniMapCmPerUnit);
			Map->UpdateRoute(View->GetActorLocation());
		}
	}
	const UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>();
	if (Economy && MoneyText)
	{
		MoneyText->SetText(DabdabaText::Format(TEXT("Hud.Money"), DabdabaText::Rupees(Economy->GetWallet().Cash), DabdabaText::Gold(Economy->GetWallet().Gold)));
	}
	if (UnreadText)
	{
		const UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(Controller);
		const int32 Unread = Phone ? Phone->GetUnreadCount(NAME_None) : 0;
		UnreadText->SetText(Unread > 0 ? FText::AsNumber(FMath::Min(Unread, 99)) : FText::GetEmpty());
	}
	UpdateStrip();

	const UDabdabaInjuryComponent* Injuries = Character ? Character->GetInjuries() : nullptr;
	EDabdabaBodyPart Part = EDabdabaBodyPart::Torso;
	const FText Injury = Injuries ? DescribeInjury(Injuries->GetBodyParts(), Part) : FText::GetEmpty();
	SetShown(BodyBox, !Injury.IsEmpty());
	if (InjuryText)
	{
		InjuryText->SetText(Injury);
	}
	if (DownedText && Injuries)
	{
		DownedText->SetText(Injuries->IsAmbulanceOnTheWay()
			? DabdabaText::Format(TEXT("Downed.AmbulanceComing"), Injuries->GetAmbulanceSecondsLeft())
			: DabdabaText::Format(TEXT("Downed.TimeLeft"), Injuries->GetDownedSecondsLeft()));
	}
	if (ContextBox && ContextText)
	{
		FText Label;
		if (!FindInteractable(Label) && Injuries && Injuries->IsBleeding())
		{
			Label = DabdabaText::Get(TEXT("Hud.UseFirstAid"));
		}
		ContextBox->SetVisibility(Label.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		ContextText->SetText(Label);
	}
	const UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(Character);
	if (Combat && AmmoText)
	{
		AmmoText->SetText(Combat->IsReloading() ? DabdabaText::Get(TEXT("Hud.Reloading")) : DabdabaText::Format(TEXT("Hud.Ammo"), Combat->GetAmmoInMagazine(), Combat->GetReserveAmmo()));
	}

	const UDabdabaJobComponent* Job = UDabdabaJobComponent::Get(Character);
	const bool bTask = Job && !Job->GetActiveJob().IsNone() && !Job->GetTaskState().Instruction.IsEmpty();
	const UDabdabaStoryComponent* Story = UDabdabaStoryComponent::Get(Controller);
	const FText StoryTask = Story && !bTask ? Story->GetObjectiveText() : FText::GetEmpty();
	SetShown(TaskBox, bTask || !StoryTask.IsEmpty());
	if (!StoryTask.IsEmpty() && TaskText)
	{
		const float Metres = Story->GetDistanceM();
		const FText Where = Metres >= 0.f ? DabdabaText::Format(TEXT("Hud.Task"), StoryTask, DabdabaText::Format(TEXT("Common.Metres"), FMath::RoundToInt(Metres))) : StoryTask;
		TaskText->SetText(Story->GetView().Suspicion > 0.f ? DabdabaText::Format(TEXT("Story.Watched"), Where, FMath::RoundToInt(Story->GetView().Suspicion * 100.f)) : Where);
	}
	if (bTask && TaskText)
	{
		const FDabdabaJobTaskState& Task = Job->GetTaskState();
		const FText Distance = DabdabaText::Format(TEXT("Common.Metres"), FMath::RoundToInt(Task.DistanceM));
		if (Task.DeadlineUnix > 0 && Time)
		{
			const int64 Left = FMath::Max<int64>(0, Task.DeadlineUnix - Time->GetServerUnixSeconds());
			TaskText->SetText(DabdabaText::Format(TEXT("Hud.TaskTimed"), Task.Instruction, Distance, FText::FromString(FString::Printf(TEXT("%lld:%02lld"), Left / 60, Left % 60))));
		}
		else
		{
			TaskText->SetText(DabdabaText::Format(TEXT("Hud.Task"), Task.Instruction, Distance));
		}
	}

	const bool bSpeaking = FPlatformTime::Seconds() < SubtitleUntil;
	SetShown(SubtitleBox, bSpeaking);
	if (bSpeaking && SubtitleText)
	{
		SubtitleText->SetText(Subtitle);
	}
}

void UDabdabaHud::UpdateStrip()
{
	const ADabdabaVehiclePawn* Vehicle = GetVehicle();
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	if (!Vehicle || !Character || !SpeedText)
	{
		return;
	}
	SpeedText->SetText(FText::AsNumber(FMath::RoundToInt(FMath::Abs(Vehicle->GetSpeedKmh()))));
	const int32 Gear = Vehicle->GetGear();
	GearText->SetText(Gear > 0 ? FText::AsNumber(Gear) : DabdabaText::Get(Gear < 0 ? TEXT("Hud.Reverse") : TEXT("Hud.Neutral")));
	const FDabdabaVehicleRow* Row = Vehicle->GetRow();
	const float Fuel = Vehicle->GetFuelLitres();
	const bool bReserve = Row && Row->TankL > 0.f && Fuel < Row->TankL * 0.15f;
	FuelText->SetText(DabdabaText::Format(bReserve ? TEXT("Hud.FuelReserve") : TEXT("Hud.FuelAmount"), FText::FromString(FString::Printf(TEXT("%.1f"), Fuel))));
	FuelText->SetColorAndOpacity(FSlateColor(UDabdabaUIStyle::Colour(bReserve ? EDabdabaUIColour::Saffron : EDabdabaUIColour::Paper)));
	const bool bBike = Row && Row->bHelmetRequired;
	const bool bSafe = bBike ? Character->IsWearingHelmet() : Character->IsWearingSeatbelt();
	HelmetText->SetText(DabdabaText::Get(bBike ? (bSafe ? TEXT("Hud.HelmetOn") : TEXT("Hud.HelmetOff")) : (bSafe ? TEXT("Hud.BeltOn") : TEXT("Hud.BeltOff"))));
	HelmetText->SetColorAndOpacity(FSlateColor(UDabdabaUIStyle::Colour(bSafe ? EDabdabaUIColour::Teal : EDabdabaUIColour::Siren)));
	const int32 Riders = Vehicle->GetPassengers().Num();
	PillionText->SetText(Vehicle->IsBrokenDown() ? DabdabaText::Get(TEXT("Hud.BrokenDown")) : Riders > 0 ? DabdabaText::Format(TEXT("Hud.Passengers"), Riders) : DabdabaText::Get(TEXT("Hud.NoPassengers")));
}
