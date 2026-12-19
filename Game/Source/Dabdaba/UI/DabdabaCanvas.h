// A widget drawn by a function, and the drawing helpers behind every icon, map, diagram and joystick in the UI.

#pragma once

#include "Components/Widget.h"
#include "CoreMinimal.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "UI/DabdabaUIStyle.h"
#include "DabdabaCanvas.generated.h"

class SDabdabaCanvas;

/** Every meaning shown by colour also has its own shape (docs/01_Game_design.md, "Readability"). */
UENUM(BlueprintType)
enum class EDabdabaShape : uint8
{
	Circle,
	Ring,
	Square,
	Shield,
	Triangle,
	/** A ring with a bar: the safe zone sign. */
	SafeRing,
	Star,
	Diamond,
	/** Points up; the player on a map. */
	Arrow,
	Cross,
	Phone,
	Mic,
	/** A microphone with a line through it. */
	MicOff
};

/** One painting pass. Positions are local to the widget, in slate units. */
struct DABDABA_API FDabdabaPainter
{
	FDabdabaPainter(const FGeometry& InGeometry, FSlateWindowElementList& InElements, int32 InLayer);

	FVector2f Size() const;
	/** Draws later calls above earlier ones. */
	void NextLayer() { ++Layer; }

	/** Fills a shape that its centre can see in every direction. */
	void Fill(const TArray<FVector2f>& Points, const FLinearColor& Colour);
	void Line(const TArray<FVector2f>& Points, const FLinearColor& Colour, float Width, bool bClosed = false);
	void Circle(const FVector2f& Centre, float Radius, const FLinearColor& Colour);
	void Ring(const FVector2f& Centre, float Radius, const FLinearColor& Colour, float Width, float FromTurn = 0.f, float ToTurn = 1.f);
	void Box(const FVector2f& Min, const FVector2f& Max, float Radius, const FLinearColor& Colour, float OutlineWidth = 0.f);
	void Shape(EDabdabaShape Kind, const FVector2f& Centre, float Extent, const FLinearColor& Colour);
	/** The player marker. Yaw is the world yaw: 0 faces east, which is right on a north-up map. */
	void PlayerArrow(const FVector2f& Centre, float Yaw, float Extent, const FLinearColor& Colour);
	void Text(const FText& Content, const FVector2f& At, const FSlateFontInfo& Font, const FLinearColor& Colour, bool bCentred = false);

	const FGeometry& Geometry;
	FSlateWindowElementList& Elements;
	int32 Layer;
};

enum class EDabdabaPointerPhase : uint8
{
	Down,
	Move,
	Up
};

UCLASS()
class DABDABA_API UDabdabaCanvas : public UWidget
{
	GENERATED_BODY()

public:
	/** Called on every paint. */
	TFunction<void(FDabdabaPainter&)> OnDraw;

	/** Touches inside the widget, in local units. Return true to keep the touch until it lifts. */
	TFunction<bool(EDabdabaPointerPhase, const FVector2f& Local, const FVector2f& LocalSize)> OnPointer;

	/** Natural size in slate units; a size box or canvas slot can override it. */
	FVector2D NaturalSize = FVector2D(32.0, 32.0);

	void Repaint();

	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	friend class SDabdabaCanvas;
	TSharedPtr<SDabdabaCanvas> Slate;
};
