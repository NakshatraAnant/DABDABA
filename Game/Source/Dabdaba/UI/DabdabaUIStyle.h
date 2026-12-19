// The UI palette, fonts and button styles from docs/01_Game_design.md, "User interface".

#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateTypes.h"
#include "UObject/Object.h"
#include "DabdabaUIStyle.generated.h"

UENUM(BlueprintType)
enum class EDabdabaUIColour : uint8
{
	Ink,
	/** Ink at 85% opacity, for panels over the game. */
	Panel,
	Paper,
	Saffron,
	Teal,
	Siren,
	PoliceBlue,
	Gold,
	/** Muted text on dark panels. */
	Muted,
	/** Placeholder and disabled text. */
	Faint,
	Card,
	Line,
	Violet,
	DeepViolet,
	PhoneBody,
	MessageGreen,
	PictureSlot,
	MapGround,
	MapWater,
	MapBlockA,
	MapBlockB,
	MapRoad,
	/** 60% black behind HUD elements. */
	HudShade,
	Clear
};

UENUM(BlueprintType)
enum class EDabdabaColourBlindMode : uint8
{
	Off,
	Protanopia,
	Deuteranopia,
	Tritanopia
};

UENUM(BlueprintType)
enum class EDabdabaButtonStyle : uint8
{
	/** Saffron pill: the one main action on a screen. */
	Primary,
	/** Outlined pill. */
	Outline,
	/** Gold outline, for prices in Gold. */
	Gold,
	/** Outlined red, for deleting, blocking and reporting. */
	Danger,
	/** Filled dark row, for lists. */
	Row,
	/** The chosen tab or option: saffron border. */
	Selected,
	/** Translucent round button over the game. */
	Hud,
	/** Light round button over the game, for the main vehicle control. */
	HudSolid,
	/** No background. */
	Bare
};

/**
 * Sizes are design units on the 844 x 390 reference screen, where one unit is about one dp on a phone. Body text is
 * never below 14 and labels never below 12 (docs/01_Game_design.md, "Readability"); smaller requests are raised.
 */
UCLASS()
class DABDABA_API UDabdabaUIStyle : public UObject
{
	GENERATED_BODY()

public:
	static constexpr float ReferenceWidth = 844.f;
	static constexpr float ReferenceHeight = 390.f;
	static constexpr float MinBody = 14.f;
	static constexpr float MinLabel = 12.f;
	static constexpr float MinTouch = 44.f;

	/** The palette colour after the active colour-blind mode. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|UI")
	static FLinearColor Colour(EDabdabaUIColour Name);

	/** The palette colour for a given mode, used by tests and by the settings preview. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|UI")
	static FLinearColor ColourFor(EDabdabaUIColour Name, EDabdabaColourBlindMode Mode);

	/** The exact sRGB value in the design document, before any colour-blind mode. */
	static FColor BaseColour(EDabdabaUIColour Name);

	/** Teko, for headings and large numbers. */
	static FSlateFontInfo Heading(float Units);

	/** Mukta, for everything else. Never smaller than MinBody. */
	static FSlateFontInfo Body(float Units, bool bBold = false);

	/** Mukta for short labels. Never smaller than MinLabel. */
	static FSlateFontInfo Label(float Units, bool bBold = false);

	static FButtonStyle Button(EDabdabaButtonStyle Style, float Radius);
	static FLinearColor ButtonText(EDabdabaButtonStyle Style);
	static FSlateBrush Rounded(EDabdabaUIColour Fill, float Radius, EDabdabaUIColour Outline = EDabdabaUIColour::Clear, float OutlineWidth = 0.f);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|UI")
	static void SetColourBlindMode(EDabdabaColourBlindMode Mode);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|UI")
	static EDabdabaColourBlindMode GetColourBlindMode();

	/** 0 = 100%, 1 = 125%, 2 = 150%. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|UI")
	static void SetTextScaleStep(int32 Step);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|UI")
	static float GetTextScale();

private:
	static FSlateFontInfo Make(bool bHeading, bool bBold, float Units);
};
