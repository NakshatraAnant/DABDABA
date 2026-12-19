// See DabdabaUIStyle.h.

#include "UI/DabdabaUIStyle.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "UI/DabdabaText.h"

namespace
{
	EDabdabaColourBlindMode ActiveMode = EDabdabaColourBlindMode::Off;
	int32 TextStep = 0;

	// Slate sizes are points at 96 dpi: 0.75 point is one design unit.
	constexpr float PointsPerUnit = 0.75f;

	/** Loads one face from Content/UI/Fonts. Empty when the file is missing; the engine font is used then. */
	TSharedPtr<const FCompositeFont> LoadFace(const TCHAR* FileName)
	{
		const FString Path = FPaths::ProjectContentDir() / TEXT("UI/Fonts") / FileName;
		if (!IFileManager::Get().FileExists(*Path))
		{
			UE_LOG(LogDabdabaUI, Warning, TEXT("Font %s is missing; using the engine font (docs/manual/WS-G.md)"), *Path);
			return nullptr;
		}
		return MakeShared<FStandaloneCompositeFont>(NAME_None, Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	}

	FColor Remap(EDabdabaUIColour Name, EDabdabaColourBlindMode Mode, FColor Base)
	{
		// Only the colours that carry meaning change. Values follow the Okabe-Ito set, lightened for dark panels (D-610).
		const bool bRedGreen = Mode == EDabdabaColourBlindMode::Protanopia || Mode == EDabdabaColourBlindMode::Deuteranopia;
		if (bRedGreen)
		{
			switch (Name)
			{
			case EDabdabaUIColour::Teal: return FColor(0x56, 0xB4, 0xE9);
			case EDabdabaUIColour::Siren: return Mode == EDabdabaColourBlindMode::Protanopia ? FColor(0xFF, 0x8A, 0x3D) : FColor(0xF0, 0x6A, 0x2C);
			case EDabdabaUIColour::Saffron: return FColor(0xF5, 0xC6, 0x3C);
			case EDabdabaUIColour::Gold: return FColor(0xF0, 0xE4, 0x42);
			case EDabdabaUIColour::PoliceBlue: return FColor(0x4A, 0x7F, 0xFF);
			default: return Base;
			}
		}
		if (Mode == EDabdabaColourBlindMode::Tritanopia)
		{
			switch (Name)
			{
			case EDabdabaUIColour::Teal: return FColor(0x00, 0xC2, 0xA0);
			case EDabdabaUIColour::Siren: return FColor(0xF0, 0x4E, 0x5E);
			case EDabdabaUIColour::Saffron: return FColor(0xFF, 0xA0, 0x8A);
			case EDabdabaUIColour::Gold: return FColor(0xFF, 0xD6, 0xD0);
			case EDabdabaUIColour::PoliceBlue: return FColor(0x3F, 0xA7, 0xD6);
			default: return Base;
			}
		}
		return Base;
	}
}

FColor UDabdabaUIStyle::BaseColour(EDabdabaUIColour Name)
{
	switch (Name)
	{
	case EDabdabaUIColour::Ink: return FColor(0x14, 0x16, 0x1C);
	case EDabdabaUIColour::Panel: return FColor(0x14, 0x16, 0x1C, 217);
	case EDabdabaUIColour::Paper: return FColor(0xF4, 0xEF, 0xE6);
	case EDabdabaUIColour::Saffron: return FColor(0xF2, 0xA3, 0x3A);
	case EDabdabaUIColour::Teal: return FColor(0x2B, 0xB5, 0xA8);
	case EDabdabaUIColour::Siren: return FColor(0xE5, 0x48, 0x4D);
	case EDabdabaUIColour::PoliceBlue: return FColor(0x4F, 0x8D, 0xF7);
	case EDabdabaUIColour::Gold: return FColor(0xE8, 0xC5, 0x47);
	case EDabdabaUIColour::Muted: return FColor(0xC9, 0xC4, 0xBA);
	case EDabdabaUIColour::Faint: return FColor(0x8A, 0x8F, 0x99);
	case EDabdabaUIColour::Card: return FColor(0x22, 0x25, 0x2D);
	case EDabdabaUIColour::Line: return FColor(0x3A, 0x3E, 0x48);
	case EDabdabaUIColour::Violet: return FColor(0x2A, 0x23, 0x40);
	case EDabdabaUIColour::DeepViolet: return FColor(0x1B, 0x18, 0x26);
	case EDabdabaUIColour::PhoneBody: return FColor(0x0C, 0x0D, 0x10);
	case EDabdabaUIColour::MessageGreen: return FColor(0x1F, 0x2A, 0x24);
	case EDabdabaUIColour::PictureSlot: return FColor(0x2B, 0x2E, 0x36);
	case EDabdabaUIColour::MapGround: return FColor(0x1C, 0x22, 0x30);
	case EDabdabaUIColour::MapWater: return FColor(0x14, 0x3A, 0x44);
	case EDabdabaUIColour::MapBlockA: return FColor(0x2A, 0x2F, 0x3D);
	case EDabdabaUIColour::MapBlockB: return FColor(0x33, 0x28, 0x3A);
	case EDabdabaUIColour::MapRoad: return FColor(0x4A, 0x4F, 0x5A);
	case EDabdabaUIColour::HudShade: return FColor(0x0C, 0x0D, 0x10, 153);
	case EDabdabaUIColour::Clear: return FColor(0, 0, 0, 0);
	}
	return FColor::White;
}

FLinearColor UDabdabaUIStyle::ColourFor(EDabdabaUIColour Name, EDabdabaColourBlindMode Mode)
{
	return FLinearColor(Remap(Name, Mode, BaseColour(Name)));
}

FLinearColor UDabdabaUIStyle::Colour(EDabdabaUIColour Name)
{
	return ColourFor(Name, ActiveMode);
}

FSlateFontInfo UDabdabaUIStyle::Make(bool bHeading, bool bBold, float Units)
{
	static const TSharedPtr<const FCompositeFont> Teko = LoadFace(TEXT("Teko-SemiBold.ttf"));
	static const TSharedPtr<const FCompositeFont> Mukta = LoadFace(TEXT("Mukta-Regular.ttf"));
	static const TSharedPtr<const FCompositeFont> MuktaBold = LoadFace(TEXT("Mukta-Bold.ttf"));
	const TSharedPtr<const FCompositeFont>& Face = bHeading ? Teko : (bBold ? MuktaBold : Mukta);
	const float Points = Units * PointsPerUnit * GetTextScale();
	return Face.IsValid() ? FSlateFontInfo(Face, Points) : FCoreStyle::GetDefaultFontStyle(bBold || bHeading ? "Bold" : "Regular", Points);
}

FSlateFontInfo UDabdabaUIStyle::Heading(float Units) { return Make(true, false, FMath::Max(Units, MinBody)); }
FSlateFontInfo UDabdabaUIStyle::Body(float Units, bool bBold) { return Make(false, bBold, FMath::Max(Units, MinBody)); }
FSlateFontInfo UDabdabaUIStyle::Label(float Units, bool bBold) { return Make(false, bBold, FMath::Max(Units, MinLabel)); }

FSlateBrush UDabdabaUIStyle::Rounded(EDabdabaUIColour Fill, float Radius, EDabdabaUIColour Outline, float OutlineWidth)
{
	return FSlateRoundedBoxBrush(Colour(Fill), Radius, Colour(Outline), OutlineWidth);
}

FButtonStyle UDabdabaUIStyle::Button(EDabdabaButtonStyle Style, float Radius)
{
	EDabdabaUIColour Fill = EDabdabaUIColour::Clear;
	EDabdabaUIColour Outline = EDabdabaUIColour::Clear;
	float Width = 0.f;
	float FillAlpha = -1.f;
	switch (Style)
	{
	case EDabdabaButtonStyle::Primary: Fill = EDabdabaUIColour::Saffron; break;
	case EDabdabaButtonStyle::Outline: Outline = EDabdabaUIColour::Line; Width = 1.5f; break;
	case EDabdabaButtonStyle::Gold: Outline = EDabdabaUIColour::Gold; Width = 1.5f; break;
	case EDabdabaButtonStyle::Danger: Outline = EDabdabaUIColour::Siren; Width = 1.5f; break;
	case EDabdabaButtonStyle::Row: Fill = EDabdabaUIColour::Card; Outline = EDabdabaUIColour::Line; Width = 1.f; break;
	case EDabdabaButtonStyle::Selected: Fill = EDabdabaUIColour::Violet; Outline = EDabdabaUIColour::Saffron; Width = 2.f; break;
	case EDabdabaButtonStyle::Hud: Fill = EDabdabaUIColour::HudShade; Outline = EDabdabaUIColour::Paper; Width = 1.5f; break;
	case EDabdabaButtonStyle::HudSolid: Fill = EDabdabaUIColour::Paper; FillAlpha = 0.85f; break;
	case EDabdabaButtonStyle::Bare: break;
	}
	FLinearColor Base = Colour(Fill);
	if (FillAlpha >= 0.f)
	{
		Base.A = FillAlpha;
	}
	// Pressed is a little lighter, or a faint wash when there is no fill, so touch always shows a response.
	FLinearColor Pressed = Fill == EDabdabaUIColour::Clear ? Colour(EDabdabaUIColour::Paper).CopyWithNewOpacity(0.15f) : FMath::Lerp(Base, FLinearColor::White, 0.18f);
	Pressed.A = FMath::Max(Pressed.A, Base.A);
	FLinearColor Off = Base;
	Off.A *= 0.4f;

	FButtonStyle Result;
	Result.SetNormal(FSlateRoundedBoxBrush(Base, Radius, Colour(Outline), Width));
	Result.SetHovered(FSlateRoundedBoxBrush(Base, Radius, Colour(Outline), Width));
	Result.SetPressed(FSlateRoundedBoxBrush(Pressed, Radius, Colour(Outline), Width));
	Result.SetDisabled(FSlateRoundedBoxBrush(Off, Radius, Colour(Outline).CopyWithNewOpacity(Outline == EDabdabaUIColour::Clear ? 0.f : 0.4f), Width));
	Result.SetNormalPadding(FMargin(0.f));
	Result.SetPressedPadding(FMargin(0.f));
	return Result;
}

FLinearColor UDabdabaUIStyle::ButtonText(EDabdabaButtonStyle Style)
{
	switch (Style)
	{
	case EDabdabaButtonStyle::Primary:
	case EDabdabaButtonStyle::HudSolid: return Colour(EDabdabaUIColour::Ink);
	case EDabdabaButtonStyle::Gold: return Colour(EDabdabaUIColour::Gold);
	case EDabdabaButtonStyle::Danger: return Colour(EDabdabaUIColour::Siren);
	default: return Colour(EDabdabaUIColour::Paper);
	}
}

void UDabdabaUIStyle::SetColourBlindMode(EDabdabaColourBlindMode Mode) { ActiveMode = Mode; }
EDabdabaColourBlindMode UDabdabaUIStyle::GetColourBlindMode() { return ActiveMode; }
void UDabdabaUIStyle::SetTextScaleStep(int32 Step) { TextStep = FMath::Clamp(Step, 0, 2); }
float UDabdabaUIStyle::GetTextScale() { return 1.f + 0.25f * TextStep; }
