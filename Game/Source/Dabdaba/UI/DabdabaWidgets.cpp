// See DabdabaWidgets.h.

#include "UI/DabdabaWidgets.h"

#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WrapBox.h"
#include "Styling/CoreStyle.h"
#include "UI/DabdabaText.h"

using FDabdabaStyle = UDabdabaUIStyle;

void UDabdabaButton::Bind()
{
	OnClicked.AddUniqueDynamic(this, &UDabdabaButton::HandleClicked);
	OnPressed.AddUniqueDynamic(this, &UDabdabaButton::HandlePressed);
	OnReleased.AddUniqueDynamic(this, &UDabdabaButton::HandleReleased);
}

void UDabdabaButton::HandleClicked()
{
	if (OnTap)
	{
		// A tap often rebuilds the screen that owns this button, so run a copy.
		const TFunction<void()> Copy = OnTap;
		Copy();
	}
}

void UDabdabaButton::HandlePressed()
{
	if (OnHold)
	{
		const TFunction<void(bool)> Copy = OnHold;
		Copy(true);
	}
}

void UDabdabaButton::HandleReleased()
{
	if (OnHold)
	{
		const TFunction<void(bool)> Copy = OnHold;
		Copy(false);
	}
}

void UDabdabaSlider::Bind()
{
	OnMouseCaptureEnd.AddUniqueDynamic(this, &UDabdabaSlider::HandleReleased);
	OnControllerCaptureEnd.AddUniqueDynamic(this, &UDabdabaSlider::HandleReleased);
}

void UDabdabaSlider::HandleReleased()
{
	if (OnDone)
	{
		const TFunction<void(float)> Copy = OnDone;
		Copy(GetValue());
	}
}

void UDabdabaInput::Bind()
{
	OnTextChanged.AddUniqueDynamic(this, &UDabdabaInput::HandleChanged);
	OnTextCommitted.AddUniqueDynamic(this, &UDabdabaInput::HandleCommitted);
}

void UDabdabaInput::HandleChanged(const FText& NewText)
{
	FString Value = NewText.ToString();
	if (Value.Len() > MaxLength)
	{
		Value.LeftInline(MaxLength);
		SetText(FText::FromString(Value));
	}
	if (OnEdit)
	{
		OnEdit(Value);
	}
}

void UDabdabaInput::HandleCommitted(const FText& NewText, ETextCommit::Type Method)
{
	if (Method == ETextCommit::OnEnter && OnSubmit)
	{
		const TFunction<void(const FString&)> Copy = OnSubmit;
		Copy(NewText.ToString().Left(MaxLength));
	}
}

UTextBlock* FDabdabaUI::Text(const FText& Content, float Units, EDabdabaUIColour Colour, bool bBold) const
{
	UTextBlock* Block = Make<UTextBlock>();
	Block->SetText(Content);
	Block->SetFont(FDabdabaStyle::Body(Units, bBold));
	Block->SetColorAndOpacity(FSlateColor(FDabdabaStyle::Colour(Colour)));
	return Block;
}

UTextBlock* FDabdabaUI::Para(const FText& Content, EDabdabaUIColour Colour, float Units) const
{
	UTextBlock* Block = Text(Content, Units, Colour);
	Block->SetAutoWrapText(true);
	return Block;
}

UTextBlock* FDabdabaUI::Small(const FText& Content, EDabdabaUIColour Colour, bool bBold) const
{
	UTextBlock* Block = Text(Content, FDabdabaStyle::MinBody, Colour);
	Block->SetFont(FDabdabaStyle::Label(FDabdabaStyle::MinLabel, bBold));
	Block->SetAutoWrapText(true);
	return Block;
}

UTextBlock* FDabdabaUI::Section(const FText& Content, EDabdabaUIColour Colour) const
{
	UTextBlock* Block = Small(Content, Colour, true);
	Block->SetTextTransformPolicy(ETextTransformPolicy::ToUpper);
	return Block;
}

UTextBlock* FDabdabaUI::Heading(const FText& Content, float Units, EDabdabaUIColour Colour) const
{
	UTextBlock* Block = Text(Content, Units, Colour);
	Block->SetFont(FDabdabaStyle::Heading(Units));
	return Block;
}

UTextBlock* FDabdabaUI::Hud(const FText& Content, float Units, EDabdabaUIColour Colour, bool bBold) const
{
	UTextBlock* Block = Text(Content, Units, Colour, bBold);
	FSlateFontInfo Font = FDabdabaStyle::Label(Units, bBold);
	Font.OutlineSettings = FFontOutlineSettings(1, FLinearColor(0.f, 0.f, 0.f, 0.85f));
	Block->SetFont(Font);
	return Block;
}

UDabdabaButton* FDabdabaUI::Tappable(UWidget* Content, TFunction<void()> OnTap, EDabdabaButtonStyle ButtonStyle, FMargin Padding, float Radius) const
{
	UDabdabaButton* Result = Make<UDabdabaButton>();
	Result->SetStyle(FDabdabaStyle::Button(ButtonStyle, Radius));
	Result->OnTap = MoveTemp(OnTap);
	Result->Bind();
	// Lists scroll under the thumb, so a tap only counts when the finger has not moved.
	Result->SetTouchMethod(EButtonTouchMethod::PreciseTap);
	if (Content)
	{
		if (UButtonSlot* Slot = Cast<UButtonSlot>(Result->AddChild(Content)))
		{
			Slot->SetPadding(Padding);
			Slot->SetHorizontalAlignment(HAlign_Fill);
			Slot->SetVerticalAlignment(VAlign_Center);
		}
	}
	return Result;
}

UDabdabaButton* FDabdabaUI::Button(const FText& Label, TFunction<void()> OnTap, EDabdabaButtonStyle ButtonStyle, float Height, bool bEnabled) const
{
	UTextBlock* Block = Text(Label, 14.f, EDabdabaUIColour::Paper, true);
	Block->SetColorAndOpacity(FSlateColor(FDabdabaStyle::ButtonText(ButtonStyle)));
	Block->SetJustification(ETextJustify::Center);
	USizeBox* Size = Make<USizeBox>();
	Size->SetMinDesiredHeight(FMath::Max(Height, 32.f));
	Size->AddChild(Stack({ FDabdabaItem(Block, 0.f, HAlign_Center, VAlign_Center) }));
	UDabdabaButton* Result = Tappable(Size, MoveTemp(OnTap), ButtonStyle, FMargin(14.f, 0.f), Height * 0.5f);
	Result->SetIsEnabled(bEnabled);
	return Result;
}

UWidget* FDabdabaUI::IconButton(EDabdabaShape IconKind, TFunction<void()> OnTap, EDabdabaButtonStyle ButtonStyle, float Size, float Radius) const
{
	UDabdabaButton* Result = Tappable(Stack({ FDabdabaItem(Icon(IconKind, EDabdabaUIColour::Paper, Size * 0.45f), 0.f, HAlign_Center, VAlign_Center) }), MoveTemp(OnTap), ButtonStyle, FMargin(0.f), Radius);
	return Sized(Result, Size, Size);
}

UDabdabaButton* FDabdabaUI::HoldButton(const FText& Label, TFunction<void(bool)> OnHold, float Size, EDabdabaButtonStyle ButtonStyle) const
{
	UTextBlock* Block = Small(Label, EDabdabaUIColour::Paper, true);
	Block->SetColorAndOpacity(FSlateColor(FDabdabaStyle::ButtonText(ButtonStyle)));
	Block->SetJustification(ETextJustify::Center);
	Block->SetAutoWrapText(false);
	UDabdabaButton* Result = Tappable(Sized(Stack({ FDabdabaItem(Block, 0.f, HAlign_Center, VAlign_Center) }), Size, Size), nullptr, ButtonStyle, FMargin(0.f), Size * 0.5f);
	Result->SetTouchMethod(EButtonTouchMethod::Down);
	Result->OnHold = MoveTemp(OnHold);
	return Result;
}

UVerticalBox* FDabdabaUI::Column(const TArray<FDabdabaItem>& Items, float Gap) const
{
	UVerticalBox* Result = Make<UVerticalBox>();
	bool bFirst = true;
	for (const FDabdabaItem& Item : Items)
	{
		if (!Item.Widget)
		{
			continue;
		}
		UVerticalBoxSlot* Slot = Result->AddChildToVerticalBox(Item.Widget);
		Slot->SetPadding(FMargin(0.f, bFirst ? 0.f : Gap, 0.f, 0.f));
		Slot->SetHorizontalAlignment(Item.H);
		Slot->SetVerticalAlignment(Item.V);
		if (Item.Fill > 0.f)
		{
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = Item.Fill;
			Slot->SetSize(Size);
		}
		bFirst = false;
	}
	return Result;
}

UHorizontalBox* FDabdabaUI::Row(const TArray<FDabdabaItem>& Items, float Gap) const
{
	UHorizontalBox* Result = Make<UHorizontalBox>();
	bool bFirst = true;
	for (const FDabdabaItem& Item : Items)
	{
		if (!Item.Widget)
		{
			continue;
		}
		UHorizontalBoxSlot* Slot = Result->AddChildToHorizontalBox(Item.Widget);
		Slot->SetPadding(FMargin(bFirst ? 0.f : Gap, 0.f, 0.f, 0.f));
		Slot->SetHorizontalAlignment(Item.H);
		Slot->SetVerticalAlignment(Item.V);
		if (Item.Fill > 0.f)
		{
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = Item.Fill;
			Slot->SetSize(Size);
		}
		bFirst = false;
	}
	return Result;
}

UWrapBox* FDabdabaUI::Wrap(const TArray<UWidget*>& Items, float Gap) const
{
	UWrapBox* Result = Make<UWrapBox>();
	Result->SetInnerSlotPadding(FVector2D(Gap, Gap));
	for (UWidget* Item : Items)
	{
		if (Item)
		{
			Result->AddChildToWrapBox(Item);
		}
	}
	return Result;
}

UOverlay* FDabdabaUI::Stack(const TArray<FDabdabaItem>& Items) const
{
	UOverlay* Result = Make<UOverlay>();
	for (const FDabdabaItem& Item : Items)
	{
		if (Item.Widget)
		{
			UOverlaySlot* Slot = Result->AddChildToOverlay(Item.Widget);
			Slot->SetHorizontalAlignment(Item.H);
			Slot->SetVerticalAlignment(Item.V);
		}
	}
	return Result;
}

UScrollBox* FDabdabaUI::Scroll(UWidget* Content, bool bHorizontal) const
{
	UScrollBox* Result = Make<UScrollBox>();
	Result->SetOrientation(bHorizontal ? Orient_Horizontal : Orient_Vertical);
	Result->SetScrollBarVisibility(bHorizontal ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	Result->AddChild(Content);
	return Result;
}

USizeBox* FDabdabaUI::Sized(UWidget* Content, float Width, float Height) const
{
	USizeBox* Result = Make<USizeBox>();
	if (Width > 0.f)
	{
		Result->SetWidthOverride(Width);
	}
	if (Height > 0.f)
	{
		Result->SetHeightOverride(Height);
	}
	if (Content)
	{
		Result->AddChild(Content);
	}
	return Result;
}

UBorder* FDabdabaUI::Box(UWidget* Content, EDabdabaUIColour Fill, float Radius, FMargin Padding, EDabdabaUIColour Outline, float OutlineWidth) const
{
	UBorder* Result = Make<UBorder>();
	Result->SetBrush(FDabdabaStyle::Rounded(Fill, Radius, Outline, OutlineWidth));
	Result->SetPadding(Padding);
	if (Content)
	{
		Result->SetContent(Content);
	}
	return Result;
}

UWidget* FDabdabaUI::Marked(UWidget* Content, EDabdabaUIColour Mark) const
{
	return Box(Row({ FDabdabaItem(Box(Space(3.f), Mark, 1.5f, FMargin(0.f))), FDabdabaItem(Content, 1.f, HAlign_Fill, VAlign_Center) }, 10.f), EDabdabaUIColour::Card, 10.f, FMargin(0.f, 8.f, 12.f, 8.f));
}

UWidget* FDabdabaUI::Rule() const
{
	return Sized(Box(nullptr, EDabdabaUIColour::Line, 0.f, FMargin(0.f)), 0.f, 1.f);
}

UWidget* FDabdabaUI::Space(float Width, float Height) const
{
	USpacer* Result = Make<USpacer>();
	Result->SetSize(FVector2D(Width, Height));
	return Result;
}

UDabdabaCanvas* FDabdabaUI::Canvas(const FVector2D& NaturalSize, TFunction<void(FDabdabaPainter&)> OnDraw) const
{
	UDabdabaCanvas* Result = Make<UDabdabaCanvas>();
	Result->NaturalSize = NaturalSize;
	Result->OnDraw = MoveTemp(OnDraw);
	Result->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Result;
}

UDabdabaCanvas* FDabdabaUI::Icon(EDabdabaShape Kind, EDabdabaUIColour Colour, float Size) const
{
	return Canvas(FVector2D(Size, Size), [Kind, Colour](FDabdabaPainter& P)
	{
		const FVector2f Area = P.Size();
		P.Shape(Kind, Area * 0.5f, FMath::Min(Area.X, Area.Y) * 0.48f, FDabdabaStyle::Colour(Colour));
	});
}

UDabdabaCanvas* FDabdabaUI::Bar(float Fraction, EDabdabaUIColour Colour, float Height, EDabdabaUIColour Back) const
{
	return Canvas(FVector2D(40.0, Height), [Fraction, Colour, Back](FDabdabaPainter& P)
	{
		const FVector2f Area = P.Size();
		const float Radius = Area.Y * 0.5f;
		P.Box(FVector2f::ZeroVector, Area, Radius, FDabdabaStyle::Colour(Back));
		P.NextLayer();
		const float Width = Area.X * FMath::Clamp(Fraction, 0.f, 1.f);
		if (Width > 0.5f)
		{
			P.Box(FVector2f::ZeroVector, FVector2f(FMath::Max(Width, Area.Y), Area.Y), Radius, FDabdabaStyle::Colour(Colour));
		}
	});
}

UDabdabaInput* FDabdabaUI::Input(const FText& Hint, const FString& Value, TFunction<void(const FString&)> OnEdit, int32 MaxLength, bool bSecret) const
{
	UDabdabaInput* Result = Make<UDabdabaInput>();
	FEditableTextBoxStyle Look = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
	const FSlateBrush Normal = FDabdabaStyle::Rounded(EDabdabaUIColour::Card, 8.f, EDabdabaUIColour::Line, 1.f);
	const FSlateBrush Focused = FDabdabaStyle::Rounded(EDabdabaUIColour::Card, 8.f, EDabdabaUIColour::Saffron, 2.f);
	Look.SetBackgroundImageNormal(Normal);
	Look.SetBackgroundImageHovered(Normal);
	Look.SetBackgroundImageFocused(Focused);
	Look.SetBackgroundImageReadOnly(Normal);
	Look.SetForegroundColor(FSlateColor(FDabdabaStyle::Colour(EDabdabaUIColour::Paper)));
	Look.SetFocusedForegroundColor(FSlateColor(FDabdabaStyle::Colour(EDabdabaUIColour::Paper)));
	Look.SetPadding(FMargin(10.f, 8.f));
	Look.TextStyle.SetFont(FDabdabaStyle::Body(14.f));
	Result->WidgetStyle = Look;
	Result->SetHintText(Hint);
	Result->SetText(FText::FromString(Value));
	Result->SetIsPassword(bSecret);
	Result->MaxLength = MaxLength;
	Result->OnEdit = MoveTemp(OnEdit);
	Result->Bind();
	return Result;
}

UWidget* FDabdabaUI::Toggle(const FText& Label, bool bOn, TFunction<void(bool)> OnSet, bool bEnabled) const
{
	// The word and the filled or empty ring both show the state, so colour is never the only sign.
	UWidget* State = Row({
		FDabdabaItem(Icon(bOn ? EDabdabaShape::Circle : EDabdabaShape::Ring, bOn ? EDabdabaUIColour::Teal : EDabdabaUIColour::Faint, 14.f), 0.f, HAlign_Center, VAlign_Center),
		FDabdabaItem(Small(DabdabaText::Get(bOn ? TEXT("Common.On") : TEXT("Common.Off")), EDabdabaUIColour::Paper, true), 0.f, HAlign_Left, VAlign_Center) }, 6.f);
	UDabdabaButton* Result = Tappable(Row({ FDabdabaItem(Para(Label, EDabdabaUIColour::Paper), 1.f, HAlign_Fill, VAlign_Center), FDabdabaItem(State, 0.f, HAlign_Right, VAlign_Center) }),
		[bOn, OnSet = MoveTemp(OnSet)]() { OnSet(!bOn); }, EDabdabaButtonStyle::Row, FMargin(12.f, 10.f));
	Result->SetIsEnabled(bEnabled);
	return Result;
}

UWidget* FDabdabaUI::Slider(const FText& Label, float Value, float Min, float Max, TFunction<void(float)> OnDone) const
{
	UDabdabaSlider* Control = Make<UDabdabaSlider>();
	Control->SetMinValue(Min);
	Control->SetMaxValue(Max);
	Control->SetValue(FMath::Clamp(Value, Min, Max));
	Control->SetSliderBarColor(FDabdabaStyle::Colour(EDabdabaUIColour::Line));
	Control->SetSliderHandleColor(FDabdabaStyle::Colour(EDabdabaUIColour::Saffron));
	Control->OnDone = MoveTemp(OnDone);
	Control->Bind();
	return Box(Column({ FDabdabaItem(Para(Label, EDabdabaUIColour::Paper)), FDabdabaItem(Sized(Control, 0.f, 32.f)) }, 2.f), EDabdabaUIColour::Card, 8.f);
}

UWidget* FDabdabaUI::Choice(const FText& Label, const TArray<FText>& Options, int32 Selected, TFunction<void(int32)> OnPick) const
{
	TArray<UWidget*> Buttons;
	for (int32 Index = 0; Index < Options.Num(); ++Index)
	{
		Buttons.Add(Button(Options[Index], [Index, OnPick]() { OnPick(Index); }, Index == Selected ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline, 40.f));
	}
	return Box(Column({ FDabdabaItem(Label.IsEmpty() ? nullptr : Para(Label, EDabdabaUIColour::Paper)), FDabdabaItem(Wrap(Buttons, 6.f)) }, 6.f), EDabdabaUIColour::Card, 8.f);
}

UCanvasPanel* FDabdabaUI::Panel() const
{
	return Make<UCanvasPanel>();
}

UCanvasPanelSlot* FDabdabaUI::Place(UCanvasPanel* Panel, UWidget* Child, FVector2D Anchor, FVector2D Pivot, FVector2D Offset, FVector2D Size, int32 ZOrder)
{
	UCanvasPanelSlot* Slot = Panel->AddChildToCanvas(Child);
	Slot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
	Slot->SetAlignment(Pivot);
	Slot->SetPosition(Offset);
	Slot->SetZOrder(ZOrder);
	if (Size.IsNearlyZero())
	{
		Slot->SetAutoSize(true);
	}
	else
	{
		Slot->SetSize(Size);
	}
	return Slot;
}

UCanvasPanelSlot* FDabdabaUI::PlaceFull(UCanvasPanel* Panel, UWidget* Child, int32 ZOrder)
{
	UCanvasPanelSlot* Slot = Panel->AddChildToCanvas(Child);
	Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	Slot->SetOffsets(FMargin(0.f));
	Slot->SetZOrder(ZOrder);
	return Slot;
}
