// See BharatUIStyle.h.

#include "UI/BharatUIStyle.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "UI/BharatText.h"

namespace
{
	EBharatColourBlindMode ActiveMode = EBharatColourBlindMode::Off;
	int32 TextStep = 0;

	// Slate sizes are points at 96 dpi: 0.75 point is one design unit.
	constexpr float PointsPerUnit = 0.75f;

	/** Loads one face from Content/UI/Fonts. Empty when the file is missing; the engine font is used then. */
	TSharedPtr<const FCompositeFont> LoadFace(const TCHAR* FileName)
	{
		const FString Path = FPaths::ProjectContentDir() / TEXT("UI/Fonts") / FileName;
		if (!IFileManager::Get().FileExists(*Path))
		{
			UE_LOG(LogBharatUI, Warning, TEXT("Font %s is missing; using the engine font (docs/manual/WS-G.md)"), *Path);
			return nullptr;
		}
		return MakeShared<FStandaloneCompositeFont>(NAME_None, Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	}

	FColor Remap(EBharatUIColour Name, EBharatColourBlindMode Mode, FColor Base)
	{
		// Only the colours that carry meaning change. Values follow the Okabe-Ito set, lightened for dark panels (D-610).
		const bool bRedGreen = Mode == EBharatColourBlindMode::Protanopia || Mode == EBharatColourBlindMode::Deuteranopia;
		if (bRedGreen)
		{
			switch (Name)
			{
			case EBharatUIColour::Teal: return FColor(0x56, 0xB4, 0xE9);
			case EBharatUIColour::Siren: return Mode == EBharatColourBlindMode::Protanopia ? FColor(0xFF, 0x8A, 0x3D) : FColor(0xF0, 0x6A, 0x2C);
			case EBharatUIColour::Saffron: return FColor(0xF5, 0xC6, 0x3C);
			case EBharatUIColour::Gold: return FColor(0xF0, 0xE4, 0x42);
			case EBharatUIColour::PoliceBlue: return FColor(0x4A, 0x7F, 0xFF);
			default: return Base;
			}
		}
		if (Mode == EBharatColourBlindMode::Tritanopia)
		{
			switch (Name)
			{
			case EBharatUIColour::Teal: return FColor(0x00, 0xC2, 0xA0);
			case EBharatUIColour::Siren: return FColor(0xF0, 0x4E, 0x5E);
			case EBharatUIColour::Saffron: return FColor(0xFF, 0xA0, 0x8A);
			case EBharatUIColour::Gold: return FColor(0xFF, 0xD6, 0xD0);
			case EBharatUIColour::PoliceBlue: return FColor(0x3F, 0xA7, 0xD6);
			default: return Base;
			}
		}
		return Base;
	}
}

FColor UBharatUIStyle::BaseColour(EBharatUIColour Name)
{
	switch (Name)
	{
	case EBharatUIColour::Ink: return FColor(0x14, 0x16, 0x1C);
	case EBharatUIColour::Panel: return FColor(0x14, 0x16, 0x1C, 217);
	case EBharatUIColour::Paper: return FColor(0xF4, 0xEF, 0xE6);
	case EBharatUIColour::Saffron: return FColor(0xF2, 0xA3, 0x3A);
	case EBharatUIColour::Teal: return FColor(0x2B, 0xB5, 0xA8);
	case EBharatUIColour::Siren: return FColor(0xE5, 0x48, 0x4D);
	case EBharatUIColour::PoliceBlue: return FColor(0x4F, 0x8D, 0xF7);
	case EBharatUIColour::Gold: return FColor(0xE8, 0xC5, 0x47);
	case EBharatUIColour::Muted: return FColor(0xC9, 0xC4, 0xBA);
	case EBharatUIColour::Faint: return FColor(0x8A, 0x8F, 0x99);
	case EBharatUIColour::Card: return FColor(0x22, 0x25, 0x2D);
	case EBharatUIColour::Line: return FColor(0x3A, 0x3E, 0x48);
	case EBharatUIColour::Violet: return FColor(0x2A, 0x23, 0x40);
	case EBharatUIColour::DeepViolet: return FColor(0x1B, 0x18, 0x26);
	case EBharatUIColour::PhoneBody: return FColor(0x0C, 0x0D, 0x10);
	case EBharatUIColour::MessageGreen: return FColor(0x1F, 0x2A, 0x24);
	case EBharatUIColour::PictureSlot: return FColor(0x2B, 0x2E, 0x36);
	case EBharatUIColour::MapGround: return FColor(0x1C, 0x22, 0x30);
	case EBharatUIColour::MapWater: return FColor(0x14, 0x3A, 0x44);
	case EBharatUIColour::MapBlockA: return FColor(0x2A, 0x2F, 0x3D);
	case EBharatUIColour::MapBlockB: return FColor(0x33, 0x28, 0x3A);
	case EBharatUIColour::MapRoad: return FColor(0x4A, 0x4F, 0x5A);
	case EBharatUIColour::HudShade: return FColor(0x0C, 0x0D, 0x10, 153);
	case EBharatUIColour::Clear: return FColor(0, 0, 0, 0);
	}
	return FColor::White;
}

FLinearColor UBharatUIStyle::ColourFor(EBharatUIColour Name, EBharatColourBlindMode Mode)
{
	return FLinearColor(Remap(Name, Mode, BaseColour(Name)));
}

FLinearColor UBharatUIStyle::Colour(EBharatUIColour Name)
{
	return ColourFor(Name, ActiveMode);
}

FSlateFontInfo UBharatUIStyle::Make(bool bHeading, bool bBold, float Units)
{
	static const TSharedPtr<const FCompositeFont> Teko = LoadFace(TEXT("Teko-SemiBold.ttf"));
	static const TSharedPtr<const FCompositeFont> Mukta = LoadFace(TEXT("Mukta-Regular.ttf"));
	static const TSharedPtr<const FCompositeFont> MuktaBold = LoadFace(TEXT("Mukta-Bold.ttf"));
	const TSharedPtr<const FCompositeFont>& Face = bHeading ? Teko : (bBold ? MuktaBold : Mukta);
	const float Points = Units * PointsPerUnit * GetTextScale();
	return Face.IsValid() ? FSlateFontInfo(Face, Points) : FCoreStyle::GetDefaultFontStyle(bBold || bHeading ? "Bold" : "Regular", Points);
}

FSlateFontInfo UBharatUIStyle::Heading(float Units) { return Make(true, false, FMath::Max(Units, MinBody)); }
FSlateFontInfo UBharatUIStyle::Body(float Units, bool bBold) { return Make(false, bBold, FMath::Max(Units, MinBody)); }
FSlateFontInfo UBharatUIStyle::Label(float Units, bool bBold) { return Make(false, bBold, FMath::Max(Units, MinLabel)); }

FSlateBrush UBharatUIStyle::Rounded(EBharatUIColour Fill, float Radius, EBharatUIColour Outline, float OutlineWidth)
{
	return FSlateRoundedBoxBrush(Colour(Fill), Radius, Colour(Outline), OutlineWidth);
}

FButtonStyle UBharatUIStyle::Button(EBharatButtonStyle Style, float Radius)
{
	EBharatUIColour Fill = EBharatUIColour::Clear;
	EBharatUIColour Outline = EBharatUIColour::Clear;
	float Width = 0.f;
	float FillAlpha = -1.f;
	switch (Style)
	{
	case EBharatButtonStyle::Primary: Fill = EBharatUIColour::Saffron; break;
	case EBharatButtonStyle::Outline: Outline = EBharatUIColour::Line; Width = 1.5f; break;
	case EBharatButtonStyle::Gold: Outline = EBharatUIColour::Gold; Width = 1.5f; break;
	case EBharatButtonStyle::Danger: Outline = EBharatUIColour::Siren; Width = 1.5f; break;
	case EBharatButtonStyle::Row: Fill = EBharatUIColour::Card; Outline = EBharatUIColour::Line; Width = 1.f; break;
	case EBharatButtonStyle::Selected: Fill = EBharatUIColour::Violet; Outline = EBharatUIColour::Saffron; Width = 2.f; break;
	case EBharatButtonStyle::Hud: Fill = EBharatUIColour::HudShade; Outline = EBharatUIColour::Paper; Width = 1.5f; break;
	case EBharatButtonStyle::HudSolid: Fill = EBharatUIColour::Paper; FillAlpha = 0.85f; break;
	case EBharatButtonStyle::Bare: break;
	}
	FLinearColor Base = Colour(Fill);
	if (FillAlpha >= 0.f)
	{
		Base.A = FillAlpha;
	}
	// Pressed is a little lighter, or a faint wash when there is no fill, so touch always shows a response.
	FLinearColor Pressed = Fill == EBharatUIColour::Clear ? Colour(EBharatUIColour::Paper).CopyWithNewOpacity(0.15f) : FMath::Lerp(Base, FLinearColor::White, 0.18f);
	Pressed.A = FMath::Max(Pressed.A, Base.A);
	FLinearColor Off = Base;
	Off.A *= 0.4f;

	FButtonStyle Result;
	Result.SetNormal(FSlateRoundedBoxBrush(Base, Radius, Colour(Outline), Width));
	Result.SetHovered(FSlateRoundedBoxBrush(Base, Radius, Colour(Outline), Width));
	Result.SetPressed(FSlateRoundedBoxBrush(Pressed, Radius, Colour(Outline), Width));
	Result.SetDisabled(FSlateRoundedBoxBrush(Off, Radius, Colour(Outline).CopyWithNewOpacity(Outline == EBharatUIColour::Clear ? 0.f : 0.4f), Width));
	Result.SetNormalPadding(FMargin(0.f));
	Result.SetPressedPadding(FMargin(0.f));
	return Result;
}

FLinearColor UBharatUIStyle::ButtonText(EBharatButtonStyle Style)
{
	switch (Style)
	{
	case EBharatButtonStyle::Primary:
	case EBharatButtonStyle::HudSolid: return Colour(EBharatUIColour::Ink);
	case EBharatButtonStyle::Gold: return Colour(EBharatUIColour::Gold);
	case EBharatButtonStyle::Danger: return Colour(EBharatUIColour::Siren);
	default: return Colour(EBharatUIColour::Paper);
	}
}

void UBharatUIStyle::SetColourBlindMode(EBharatColourBlindMode Mode) { ActiveMode = Mode; }
EBharatColourBlindMode UBharatUIStyle::GetColourBlindMode() { return ActiveMode; }
void UBharatUIStyle::SetTextScaleStep(int32 Step) { TextStep = FMath::Clamp(Step, 0, 2); }
float UBharatUIStyle::GetTextScale() { return 1.f + 0.25f * TextStep; }
