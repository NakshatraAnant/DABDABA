// See BharatWidgets.h.

#include "UI/BharatWidgets.h"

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
#include "UI/BharatText.h"

using FBharatStyle = UBharatUIStyle;

void UBharatButton::Bind()
{
	OnClicked.AddUniqueDynamic(this, &UBharatButton::HandleClicked);
	OnPressed.AddUniqueDynamic(this, &UBharatButton::HandlePressed);
	OnReleased.AddUniqueDynamic(this, &UBharatButton::HandleReleased);
}

void UBharatButton::HandleClicked()
{
	if (OnTap)
	{
		// A tap often rebuilds the screen that owns this button, so run a copy.
		const TFunction<void()> Copy = OnTap;
		Copy();
	}
}

void UBharatButton::HandlePressed()
{
	if (OnHold)
	{
		const TFunction<void(bool)> Copy = OnHold;
		Copy(true);
	}
}

void UBharatButton::HandleReleased()
{
	if (OnHold)
	{
		const TFunction<void(bool)> Copy = OnHold;
		Copy(false);
	}
}

void UBharatSlider::Bind()
{
	OnMouseCaptureEnd.AddUniqueDynamic(this, &UBharatSlider::HandleReleased);
	OnControllerCaptureEnd.AddUniqueDynamic(this, &UBharatSlider::HandleReleased);
}

void UBharatSlider::HandleReleased()
{
	if (OnDone)
	{
		const TFunction<void(float)> Copy = OnDone;
		Copy(GetValue());
	}
}

void UBharatInput::Bind()
{
	OnTextChanged.AddUniqueDynamic(this, &UBharatInput::HandleChanged);
	OnTextCommitted.AddUniqueDynamic(this, &UBharatInput::HandleCommitted);
}

void UBharatInput::HandleChanged(const FText& NewText)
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

void UBharatInput::HandleCommitted(const FText& NewText, ETextCommit::Type Method)
{
	if (Method == ETextCommit::OnEnter && OnSubmit)
	{
		const TFunction<void(const FString&)> Copy = OnSubmit;
		Copy(NewText.ToString().Left(MaxLength));
	}
}

UTextBlock* FBharatUI::Text(const FText& Content, float Units, EBharatUIColour Colour, bool bBold) const
{
	UTextBlock* Block = Make<UTextBlock>();
	Block->SetText(Content);
	Block->SetFont(FBharatStyle::Body(Units, bBold));
	Block->SetColorAndOpacity(FSlateColor(FBharatStyle::Colour(Colour)));
	return Block;
}

UTextBlock* FBharatUI::Para(const FText& Content, EBharatUIColour Colour, float Units) const
{
	UTextBlock* Block = Text(Content, Units, Colour);
	Block->SetAutoWrapText(true);
	return Block;
}

UTextBlock* FBharatUI::Small(const FText& Content, EBharatUIColour Colour, bool bBold) const
{
	UTextBlock* Block = Text(Content, FBharatStyle::MinBody, Colour);
	Block->SetFont(FBharatStyle::Label(FBharatStyle::MinLabel, bBold));
	Block->SetAutoWrapText(true);
	return Block;
}

UTextBlock* FBharatUI::Section(const FText& Content, EBharatUIColour Colour) const
{
	UTextBlock* Block = Small(Content, Colour, true);
	Block->SetTextTransformPolicy(ETextTransformPolicy::ToUpper);
	return Block;
}

UTextBlock* FBharatUI::Heading(const FText& Content, float Units, EBharatUIColour Colour) const
{
	UTextBlock* Block = Text(Content, Units, Colour);
	Block->SetFont(FBharatStyle::Heading(Units));
	return Block;
}

UTextBlock* FBharatUI::Hud(const FText& Content, float Units, EBharatUIColour Colour, bool bBold) const
{
	UTextBlock* Block = Text(Content, Units, Colour, bBold);
	FSlateFontInfo Font = FBharatStyle::Label(Units, bBold);
	Font.OutlineSettings = FFontOutlineSettings(1, FLinearColor(0.f, 0.f, 0.f, 0.85f));
	Block->SetFont(Font);
	return Block;
}

UBharatButton* FBharatUI::Tappable(UWidget* Content, TFunction<void()> OnTap, EBharatButtonStyle ButtonStyle, FMargin Padding, float Radius) const
{
	UBharatButton* Result = Make<UBharatButton>();
	Result->SetStyle(FBharatStyle::Button(ButtonStyle, Radius));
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

UBharatButton* FBharatUI::Button(const FText& Label, TFunction<void()> OnTap, EBharatButtonStyle ButtonStyle, float Height, bool bEnabled) const
{
	UTextBlock* Block = Text(Label, 14.f, EBharatUIColour::Paper, true);
	Block->SetColorAndOpacity(FSlateColor(FBharatStyle::ButtonText(ButtonStyle)));
	Block->SetJustification(ETextJustify::Center);
	USizeBox* Size = Make<USizeBox>();
	Size->SetMinDesiredHeight(FMath::Max(Height, 32.f));
	Size->AddChild(Stack({ FBharatItem(Block, 0.f, HAlign_Center, VAlign_Center) }));
	UBharatButton* Result = Tappable(Size, MoveTemp(OnTap), ButtonStyle, FMargin(14.f, 0.f), Height * 0.5f);
	Result->SetIsEnabled(bEnabled);
	return Result;
}

UWidget* FBharatUI::IconButton(EBharatShape IconKind, TFunction<void()> OnTap, EBharatButtonStyle ButtonStyle, float Size, float Radius) const
{
	UBharatButton* Result = Tappable(Stack({ FBharatItem(Icon(IconKind, EBharatUIColour::Paper, Size * 0.45f), 0.f, HAlign_Center, VAlign_Center) }), MoveTemp(OnTap), ButtonStyle, FMargin(0.f), Radius);
	return Sized(Result, Size, Size);
}

UBharatButton* FBharatUI::HoldButton(const FText& Label, TFunction<void(bool)> OnHold, float Size, EBharatButtonStyle ButtonStyle) const
{
	UTextBlock* Block = Small(Label, EBharatUIColour::Paper, true);
	Block->SetColorAndOpacity(FSlateColor(FBharatStyle::ButtonText(ButtonStyle)));
	Block->SetJustification(ETextJustify::Center);
	Block->SetAutoWrapText(false);
	UBharatButton* Result = Tappable(Sized(Stack({ FBharatItem(Block, 0.f, HAlign_Center, VAlign_Center) }), Size, Size), nullptr, ButtonStyle, FMargin(0.f), Size * 0.5f);
	Result->SetTouchMethod(EButtonTouchMethod::Down);
	Result->OnHold = MoveTemp(OnHold);
	return Result;
}

UVerticalBox* FBharatUI::Column(const TArray<FBharatItem>& Items, float Gap) const
{
	UVerticalBox* Result = Make<UVerticalBox>();
	bool bFirst = true;
	for (const FBharatItem& Item : Items)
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

UHorizontalBox* FBharatUI::Row(const TArray<FBharatItem>& Items, float Gap) const
{
	UHorizontalBox* Result = Make<UHorizontalBox>();
	bool bFirst = true;
	for (const FBharatItem& Item : Items)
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

UWrapBox* FBharatUI::Wrap(const TArray<UWidget*>& Items, float Gap) const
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

UOverlay* FBharatUI::Stack(const TArray<FBharatItem>& Items) const
{
	UOverlay* Result = Make<UOverlay>();
	for (const FBharatItem& Item : Items)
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

UScrollBox* FBharatUI::Scroll(UWidget* Content, bool bHorizontal) const
{
	UScrollBox* Result = Make<UScrollBox>();
	Result->SetOrientation(bHorizontal ? Orient_Horizontal : Orient_Vertical);
	Result->SetScrollBarVisibility(bHorizontal ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	Result->AddChild(Content);
	return Result;
}

USizeBox* FBharatUI::Sized(UWidget* Content, float Width, float Height) const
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

UBorder* FBharatUI::Box(UWidget* Content, EBharatUIColour Fill, float Radius, FMargin Padding, EBharatUIColour Outline, float OutlineWidth) const
{
	UBorder* Result = Make<UBorder>();
	Result->SetBrush(FBharatStyle::Rounded(Fill, Radius, Outline, OutlineWidth));
	Result->SetPadding(Padding);
	if (Content)
	{
		Result->SetContent(Content);
	}
	return Result;
}

UWidget* FBharatUI::Marked(UWidget* Content, EBharatUIColour Mark) const
{
	return Box(Row({ FBharatItem(Box(Space(3.f), Mark, 1.5f, FMargin(0.f))), FBharatItem(Content, 1.f, HAlign_Fill, VAlign_Center) }, 10.f), EBharatUIColour::Card, 10.f, FMargin(0.f, 8.f, 12.f, 8.f));
}

UWidget* FBharatUI::Rule() const
{
	return Sized(Box(nullptr, EBharatUIColour::Line, 0.f, FMargin(0.f)), 0.f, 1.f);
}

UWidget* FBharatUI::Space(float Width, float Height) const
{
	USpacer* Result = Make<USpacer>();
	Result->SetSize(FVector2D(Width, Height));
	return Result;
}

UBharatCanvas* FBharatUI::Canvas(const FVector2D& NaturalSize, TFunction<void(FBharatPainter&)> OnDraw) const
{
	UBharatCanvas* Result = Make<UBharatCanvas>();
	Result->NaturalSize = NaturalSize;
	Result->OnDraw = MoveTemp(OnDraw);
	Result->SetVisibility(ESlateVisibility::HitTestInvisible);
	return Result;
}

UBharatCanvas* FBharatUI::Icon(EBharatShape Kind, EBharatUIColour Colour, float Size) const
{
	return Canvas(FVector2D(Size, Size), [Kind, Colour](FBharatPainter& P)
	{
		const FVector2f Area = P.Size();
		P.Shape(Kind, Area * 0.5f, FMath::Min(Area.X, Area.Y) * 0.48f, FBharatStyle::Colour(Colour));
	});
}

UBharatCanvas* FBharatUI::Bar(float Fraction, EBharatUIColour Colour, float Height, EBharatUIColour Back) const
{
	return Canvas(FVector2D(40.0, Height), [Fraction, Colour, Back](FBharatPainter& P)
	{
		const FVector2f Area = P.Size();
		const float Radius = Area.Y * 0.5f;
		P.Box(FVector2f::ZeroVector, Area, Radius, FBharatStyle::Colour(Back));
		P.NextLayer();
		const float Width = Area.X * FMath::Clamp(Fraction, 0.f, 1.f);
		if (Width > 0.5f)
		{
			P.Box(FVector2f::ZeroVector, FVector2f(FMath::Max(Width, Area.Y), Area.Y), Radius, FBharatStyle::Colour(Colour));
		}
	});
}

UBharatInput* FBharatUI::Input(const FText& Hint, const FString& Value, TFunction<void(const FString&)> OnEdit, int32 MaxLength, bool bSecret) const
{
	UBharatInput* Result = Make<UBharatInput>();
	FEditableTextBoxStyle Look = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
	const FSlateBrush Normal = FBharatStyle::Rounded(EBharatUIColour::Card, 8.f, EBharatUIColour::Line, 1.f);
	const FSlateBrush Focused = FBharatStyle::Rounded(EBharatUIColour::Card, 8.f, EBharatUIColour::Saffron, 2.f);
	Look.SetBackgroundImageNormal(Normal);
	Look.SetBackgroundImageHovered(Normal);
	Look.SetBackgroundImageFocused(Focused);
	Look.SetBackgroundImageReadOnly(Normal);
	Look.SetForegroundColor(FSlateColor(FBharatStyle::Colour(EBharatUIColour::Paper)));
	Look.SetFocusedForegroundColor(FSlateColor(FBharatStyle::Colour(EBharatUIColour::Paper)));
	Look.SetPadding(FMargin(10.f, 8.f));
	Look.TextStyle.SetFont(FBharatStyle::Body(14.f));
	Result->WidgetStyle = Look;
	Result->SetHintText(Hint);
	Result->SetText(FText::FromString(Value));
	Result->SetIsPassword(bSecret);
	Result->MaxLength = MaxLength;
	Result->OnEdit = MoveTemp(OnEdit);
	Result->Bind();
	return Result;
}

UWidget* FBharatUI::Toggle(const FText& Label, bool bOn, TFunction<void(bool)> OnSet, bool bEnabled) const
{
	// The word and the filled or empty ring both show the state, so colour is never the only sign.
	UWidget* State = Row({
		FBharatItem(Icon(bOn ? EBharatShape::Circle : EBharatShape::Ring, bOn ? EBharatUIColour::Teal : EBharatUIColour::Faint, 14.f), 0.f, HAlign_Center, VAlign_Center),
		FBharatItem(Small(BharatText::Get(bOn ? TEXT("Common.On") : TEXT("Common.Off")), EBharatUIColour::Paper, true), 0.f, HAlign_Left, VAlign_Center) }, 6.f);
	UBharatButton* Result = Tappable(Row({ FBharatItem(Para(Label, EBharatUIColour::Paper), 1.f, HAlign_Fill, VAlign_Center), FBharatItem(State, 0.f, HAlign_Right, VAlign_Center) }),
		[bOn, OnSet = MoveTemp(OnSet)]() { OnSet(!bOn); }, EBharatButtonStyle::Row, FMargin(12.f, 10.f));
	Result->SetIsEnabled(bEnabled);
	return Result;
}

UWidget* FBharatUI::Slider(const FText& Label, float Value, float Min, float Max, TFunction<void(float)> OnDone) const
{
	UBharatSlider* Control = Make<UBharatSlider>();
	Control->SetMinValue(Min);
	Control->SetMaxValue(Max);
	Control->SetValue(FMath::Clamp(Value, Min, Max));
	Control->SetSliderBarColor(FBharatStyle::Colour(EBharatUIColour::Line));
	Control->SetSliderHandleColor(FBharatStyle::Colour(EBharatUIColour::Saffron));
	Control->OnDone = MoveTemp(OnDone);
	Control->Bind();
	return Box(Column({ FBharatItem(Para(Label, EBharatUIColour::Paper)), FBharatItem(Sized(Control, 0.f, 32.f)) }, 2.f), EBharatUIColour::Card, 8.f);
}

UWidget* FBharatUI::Choice(const FText& Label, const TArray<FText>& Options, int32 Selected, TFunction<void(int32)> OnPick) const
{
	TArray<UWidget*> Buttons;
	for (int32 Index = 0; Index < Options.Num(); ++Index)
	{
		Buttons.Add(Button(Options[Index], [Index, OnPick]() { OnPick(Index); }, Index == Selected ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline, 40.f));
	}
	return Box(Column({ FBharatItem(Label.IsEmpty() ? nullptr : Para(Label, EBharatUIColour::Paper)), FBharatItem(Wrap(Buttons, 6.f)) }, 6.f), EBharatUIColour::Card, 8.f);
}

UCanvasPanel* FBharatUI::Panel() const
{
	return Make<UCanvasPanel>();
}

UCanvasPanelSlot* FBharatUI::Place(UCanvasPanel* Panel, UWidget* Child, FVector2D Anchor, FVector2D Pivot, FVector2D Offset, FVector2D Size, int32 ZOrder)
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

UCanvasPanelSlot* FBharatUI::PlaceFull(UCanvasPanel* Panel, UWidget* Child, int32 ZOrder)
{
	UCanvasPanelSlot* Slot = Panel->AddChildToCanvas(Child);
	Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	Slot->SetOffsets(FMargin(0.f));
	Slot->SetZOrder(ZOrder);
	return Slot;
}
