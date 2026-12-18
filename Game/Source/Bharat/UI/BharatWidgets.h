// Small controls with C++ handlers, and the builder every screen uses to lay itself out in code (D-042).

#pragma once

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/Overlay.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/SlateWrapperTypes.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/WrapBox.h"
#include "CoreMinimal.h"
#include "Types/SlateEnums.h"
#include "UI/BharatCanvas.h"
#include "UI/BharatUIStyle.h"
#include "BharatWidgets.generated.h"


UCLASS()
class BHARAT_API UBharatButton : public UButton
{
	GENERATED_BODY()

public:
	TFunction<void()> OnTap;
	TFunction<void(bool bDown)> OnHold;

	void Bind();

private:
	UFUNCTION() void HandleClicked();
	UFUNCTION() void HandlePressed();
	UFUNCTION() void HandleReleased();
};

UCLASS()
class BHARAT_API UBharatSlider : public USlider
{
	GENERATED_BODY()

public:
	/** Sent when the thumb is let go, so a drag saves once. */
	TFunction<void(float)> OnDone;

	void Bind();

private:
	UFUNCTION() void HandleReleased();
};

UCLASS()
class BHARAT_API UBharatInput : public UEditableTextBox
{
	GENERATED_BODY()

public:
	TFunction<void(const FString&)> OnEdit;
	TFunction<void(const FString&)> OnSubmit;

	void Bind();
	/** Longer text is cut while typing. */
	int32 MaxLength = 200;

private:
	UFUNCTION() void HandleChanged(const FText& NewText);
	UFUNCTION() void HandleCommitted(const FText& NewText, ETextCommit::Type Method);
};

/** One child of a row or column. Fill is its share of spare space; 0 keeps its natural size. */
struct FBharatItem
{
	FBharatItem(UWidget* InWidget, float InFill = 0.f, EHorizontalAlignment InH = HAlign_Fill, EVerticalAlignment InV = VAlign_Fill)
		: Widget(InWidget)
		, Fill(InFill)
		, H(InH)
		, V(InV)
	{
	}

	UWidget* Widget;
	float Fill;
	EHorizontalAlignment H;
	EVerticalAlignment V;
};

/** Makes styled widgets inside one widget tree. */
class BHARAT_API FBharatUI
{
public:
	explicit FBharatUI(UWidgetTree& InTree)
		: Tree(InTree)
	{
	}

	UTextBlock* Text(const FText& Content, float Units = 14.f, EBharatUIColour Colour = EBharatUIColour::Paper, bool bBold = false) const;
	/** Text that wraps to its column. */
	UTextBlock* Para(const FText& Content, EBharatUIColour Colour = EBharatUIColour::Muted, float Units = 14.f) const;
	UTextBlock* Small(const FText& Content, EBharatUIColour Colour = EBharatUIColour::Muted, bool bBold = false) const;
	/** Bold saffron section label. */
	UTextBlock* Section(const FText& Content, EBharatUIColour Colour = EBharatUIColour::Saffron) const;
	UTextBlock* Heading(const FText& Content, float Units = 28.f, EBharatUIColour Colour = EBharatUIColour::Paper) const;
	/** Text with a dark outline, readable over the game. */
	UTextBlock* Hud(const FText& Content, float Units = 14.f, EBharatUIColour Colour = EBharatUIColour::Paper, bool bBold = false) const;

	UBharatButton* Button(const FText& Label, TFunction<void()> OnTap, EBharatButtonStyle Style = EBharatButtonStyle::Outline, float Height = 44.f, bool bEnabled = true) const;
	/** A button around any content, for list rows and cards. */
	UBharatButton* Tappable(UWidget* Content, TFunction<void()> OnTap, EBharatButtonStyle Style = EBharatButtonStyle::Row, FMargin Padding = FMargin(12.f, 8.f), float Radius = 8.f) const;
	UWidget* IconButton(EBharatShape Icon, TFunction<void()> OnTap, EBharatButtonStyle Style = EBharatButtonStyle::Outline, float Size = 44.f, float Radius = 22.f) const;
	/** A round HUD button that reports press and release. */
	UBharatButton* HoldButton(const FText& Label, TFunction<void(bool)> OnHold, float Size, EBharatButtonStyle Style = EBharatButtonStyle::Hud) const;

	UVerticalBox* Column(const TArray<FBharatItem>& Items, float Gap = 8.f) const;
	UHorizontalBox* Row(const TArray<FBharatItem>& Items, float Gap = 8.f) const;
	UWrapBox* Wrap(const TArray<UWidget*>& Items, float Gap = 8.f) const;
	UOverlay* Stack(const TArray<FBharatItem>& Items) const;
	UScrollBox* Scroll(UWidget* Content, bool bHorizontal = false) const;
	USizeBox* Sized(UWidget* Content, float Width, float Height = 0.f) const;
	UBorder* Box(UWidget* Content, EBharatUIColour Fill = EBharatUIColour::Card, float Radius = 10.f, FMargin Padding = FMargin(12.f, 10.f), EBharatUIColour Outline = EBharatUIColour::Clear, float OutlineWidth = 0.f) const;
	/** A card with a coloured strip on its left edge. */
	UWidget* Marked(UWidget* Content, EBharatUIColour Mark) const;
	UWidget* Rule() const;
	UWidget* Space(float Width, float Height = 0.f) const;

	UBharatCanvas* Icon(EBharatShape Kind, EBharatUIColour Colour, float Size = 16.f) const;
	UBharatCanvas* Bar(float Fraction, EBharatUIColour Colour, float Height = 6.f, EBharatUIColour Back = EBharatUIColour::Line) const;
	UBharatCanvas* Canvas(const FVector2D& NaturalSize, TFunction<void(FBharatPainter&)> OnDraw) const;

	UBharatInput* Input(const FText& Hint, const FString& Value, TFunction<void(const FString&)> OnEdit, int32 MaxLength = 200, bool bSecret = false) const;
	/** A labelled row with an On/Off button. */
	UWidget* Toggle(const FText& Label, bool bOn, TFunction<void(bool)> OnSet, bool bEnabled = true) const;
	UWidget* Slider(const FText& Label, float Value, float Min, float Max, TFunction<void(float)> OnDone) const;
	/** A labelled row of choices with one selected. */
	UWidget* Choice(const FText& Label, const TArray<FText>& Options, int32 Selected, TFunction<void(int32)> OnPick) const;

	UCanvasPanel* Panel() const;
	/** Places Child on a canvas by anchor (0-1), pivot, offset and size. A zero size fits the content. */
	static UCanvasPanelSlot* Place(UCanvasPanel* Panel, UWidget* Child, FVector2D Anchor, FVector2D Pivot, FVector2D Offset, FVector2D Size = FVector2D::ZeroVector, int32 ZOrder = 0);
	static UCanvasPanelSlot* PlaceFull(UCanvasPanel* Panel, UWidget* Child, int32 ZOrder = 0);

	template <typename T>
	T* Make() const
	{
		return Tree.ConstructWidget<T>(T::StaticClass());
	}

	UWidgetTree& Tree;
};
