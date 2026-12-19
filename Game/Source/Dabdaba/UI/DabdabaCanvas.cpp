// See DabdabaCanvas.h.

#include "UI/DabdabaCanvas.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

FDabdabaPainter::FDabdabaPainter(const FGeometry& InGeometry, FSlateWindowElementList& InElements, int32 InLayer)
	: Geometry(InGeometry)
	, Elements(InElements)
	, Layer(InLayer)
{
}

FVector2f FDabdabaPainter::Size() const
{
	return FVector2f(Geometry.GetLocalSize());
}

void FDabdabaPainter::Fill(const TArray<FVector2f>& Points, const FLinearColor& Colour)
{
	if (Points.Num() < 3)
	{
		return;
	}
	FVector2f Centre = FVector2f::ZeroVector;
	for (const FVector2f& Point : Points)
	{
		Centre += Point;
	}
	Centre /= static_cast<float>(Points.Num());

	const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
	const FColor Tint = Colour.ToFColor(true);
	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indices;
	Vertices.Reserve(Points.Num() + 1);
	Indices.Reserve(Points.Num() * 3);
	Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Centre, FVector2f(0.5f, 0.5f), Tint));
	for (const FVector2f& Point : Points)
	{
		Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Point, FVector2f(0.5f, 0.5f), Tint));
	}
	for (int32 Index = 0; Index < Points.Num(); ++Index)
	{
		Indices.Add(0);
		Indices.Add(static_cast<SlateIndex>(Index + 1));
		Indices.Add(static_cast<SlateIndex>((Index + 1) % Points.Num() + 1));
	}
	const FSlateResourceHandle White = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("GenericWhiteBox"));
	FSlateDrawElement::MakeCustomVerts(Elements, Layer, White, Vertices, Indices, nullptr, 0, 0);
}

void FDabdabaPainter::Line(const TArray<FVector2f>& Points, const FLinearColor& Colour, float Width, bool bClosed)
{
	if (Points.Num() < 2)
	{
		return;
	}
	TArray<FVector2f> Path = Points;
	if (bClosed)
	{
		Path.Add(Points[0]);
	}
	FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), MoveTemp(Path), ESlateDrawEffect::None, Colour, true, Width);
}

namespace
{
	TArray<FVector2f> ArcPoints(const FVector2f& Centre, float Radius, float FromTurn, float ToTurn)
	{
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Radius * 0.9f * FMath::Abs(ToTurn - FromTurn)) + 6, 8, 64);
		TArray<FVector2f> Points;
		Points.Reserve(Steps + 1);
		for (int32 Index = 0; Index <= Steps; ++Index)
		{
			// A turn of 0 is the top of the circle, going clockwise.
			const float Angle = UE_TWO_PI * FMath::Lerp(FromTurn, ToTurn, static_cast<float>(Index) / Steps) - UE_HALF_PI;
			Points.Add(Centre + Radius * FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)));
		}
		return Points;
	}
}

void FDabdabaPainter::Circle(const FVector2f& Centre, float Radius, const FLinearColor& Colour)
{
	Box(Centre - FVector2f(Radius, Radius), Centre + FVector2f(Radius, Radius), Radius, Colour);
}

void FDabdabaPainter::Ring(const FVector2f& Centre, float Radius, const FLinearColor& Colour, float Width, float FromTurn, float ToTurn)
{
	if (ToTurn > FromTurn)
	{
		Line(ArcPoints(Centre, Radius, FromTurn, ToTurn), Colour, Width);
	}
}

void FDabdabaPainter::Box(const FVector2f& Min, const FVector2f& Max, float Radius, const FLinearColor& Colour, float OutlineWidth)
{
	const bool bOutline = OutlineWidth > 0.f;
	const FSlateRoundedBoxBrush Brush(bOutline ? FLinearColor::Transparent : Colour, Radius, bOutline ? Colour : FLinearColor::Transparent, OutlineWidth);
	const FVector2f BoxSize = Max - Min;
	FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(BoxSize, FSlateLayoutTransform(Min)), &Brush, ESlateDrawEffect::None, FLinearColor::White);
}

void FDabdabaPainter::Shape(EDabdabaShape Kind, const FVector2f& Centre, float Extent, const FLinearColor& Colour)
{
	const float E = Extent;
	const float Stroke = FMath::Max(1.5f, E * 0.25f);
	auto At = [&Centre, E](float X, float Y) { return Centre + E * FVector2f(X, Y); };
	switch (Kind)
	{
	case EDabdabaShape::Circle: Circle(Centre, E, Colour); break;
	case EDabdabaShape::Ring: Ring(Centre, E - Stroke * 0.5f, Colour, Stroke); break;
	case EDabdabaShape::Square: Box(At(-0.9f, -0.9f), At(0.9f, 0.9f), 0.f, Colour); break;
	case EDabdabaShape::Shield:
		Fill({ At(0.f, -1.f), At(0.85f, -0.6f), At(0.85f, 0.1f), At(0.5f, 0.7f), At(0.f, 1.f), At(-0.5f, 0.7f), At(-0.85f, 0.1f), At(-0.85f, -0.6f) }, Colour);
		break;
	case EDabdabaShape::Triangle: Fill({ At(0.f, -0.95f), At(1.f, 0.85f), At(-1.f, 0.85f) }, Colour); break;
	case EDabdabaShape::SafeRing:
		Ring(Centre, E - Stroke * 0.5f, Colour, Stroke);
		Line({ At(-0.45f, 0.f), At(0.45f, 0.f) }, Colour, Stroke);
		break;
	case EDabdabaShape::Star:
	{
		TArray<FVector2f> Points;
		for (int32 Index = 0; Index < 10; ++Index)
		{
			const float Radius = Index % 2 == 0 ? 1.f : 0.45f;
			const float Angle = Index * UE_PI / 5.f - UE_HALF_PI;
			Points.Add(At(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle)));
		}
		Fill(Points, Colour);
		break;
	}
	case EDabdabaShape::Diamond: Fill({ At(0.f, -1.f), At(0.8f, 0.f), At(0.f, 1.f), At(-0.8f, 0.f) }, Colour); break;
	case EDabdabaShape::Arrow:
		Fill({ At(0.f, -1.f), At(0.75f, 0.9f), At(0.f, 0.45f) }, Colour);
		Fill({ At(0.f, -1.f), At(0.f, 0.45f), At(-0.75f, 0.9f) }, Colour);
		break;
	case EDabdabaShape::Cross:
		Line({ At(-0.7f, -0.7f), At(0.7f, 0.7f) }, Colour, Stroke);
		Line({ At(0.7f, -0.7f), At(-0.7f, 0.7f) }, Colour, Stroke);
		break;
	case EDabdabaShape::Phone:
		Box(At(-0.55f, -0.95f), At(0.55f, 0.95f), E * 0.2f, Colour, Stroke * 0.8f);
		Line({ At(-0.12f, 0.6f), At(0.12f, 0.6f) }, Colour, Stroke * 0.8f);
		break;
	case EDabdabaShape::Mic:
	case EDabdabaShape::MicOff:
	{
		Box(At(-0.3f, -0.95f), At(0.3f, 0.2f), E * 0.3f, Colour);
		const TArray<FVector2f> Cradle = ArcPoints(At(0.f, 0.f), E * 0.6f, 0.27f, 0.73f);
		Line(Cradle, Colour, Stroke * 0.7f);
		Line({ At(0.f, 0.6f), At(0.f, 0.95f) }, Colour, Stroke * 0.7f);
		if (Kind == EDabdabaShape::MicOff)
		{
			Line({ At(-0.8f, -0.8f), At(0.8f, 0.8f) }, Colour, Stroke);
		}
		break;
	}
	}
}

void FDabdabaPainter::PlayerArrow(const FVector2f& Centre, float Yaw, float Extent, const FLinearColor& Colour)
{
	const float Turn = FMath::DegreesToRadians(Yaw + 90.f);
	auto At = [&Centre, Turn, Extent](float X, float Y)
	{
		return Centre + Extent * FVector2f(X * FMath::Cos(Turn) - Y * FMath::Sin(Turn), X * FMath::Sin(Turn) + Y * FMath::Cos(Turn));
	};
	Fill({ At(0.f, -1.f), At(0.75f, 0.9f), At(0.f, 0.45f) }, Colour);
	Fill({ At(0.f, -1.f), At(0.f, 0.45f), At(-0.75f, 0.9f) }, Colour);
}

void FDabdabaPainter::Text(const FText& Content, const FVector2f& At, const FSlateFontInfo& Font, const FLinearColor& Colour, bool bCentred)
{
	FVector2f Place = At;
	const FVector2f TextSize(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Content, Font));
	if (bCentred)
	{
		Place -= TextSize * 0.5f;
	}
	FSlateDrawElement::MakeText(Elements, Layer, Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(Place)), Content, Font, ESlateDrawEffect::None, Colour);
}

class SDabdabaCanvas : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SDabdabaCanvas) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, UDabdabaCanvas* InOwner)
	{
		Owner = InOwner;
		SetClipping(EWidgetClipping::ClipToBounds);
	}

	virtual FVector2D ComputeDesiredSize(float) const override
	{
		return Owner.IsValid() ? Owner->NaturalSize : FVector2D::ZeroVector;
	}

	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
	{
		FDabdabaPainter Painter(Geometry, Elements, Layer);
		if (Owner.IsValid() && Owner->OnDraw)
		{
			Owner->OnDraw(Painter);
		}
		return Painter.Layer;
	}

	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override { return Begin(Geometry, Event); }
	virtual FReply OnTouchStarted(const FGeometry& Geometry, const FPointerEvent& Event) override { return Begin(Geometry, Event); }
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override { return Move(Geometry, Event); }
	virtual FReply OnTouchMoved(const FGeometry& Geometry, const FPointerEvent& Event) override { return Move(Geometry, Event); }
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override { return End(Geometry, Event); }
	virtual FReply OnTouchEnded(const FGeometry& Geometry, const FPointerEvent& Event) override { return End(Geometry, Event); }

	virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override
	{
		if (Pointer == static_cast<int32>(Event.PointerIndex) && Owner.IsValid() && Owner->OnPointer)
		{
			Pointer = INDEX_NONE;
			Owner->OnPointer(EDabdabaPointerPhase::Up, LastLocal, LastSize);
		}
	}

private:
	FReply Begin(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		if (!Owner.IsValid() || !Owner->OnPointer || Pointer != INDEX_NONE || !Send(EDabdabaPointerPhase::Down, Geometry, Event))
		{
			return FReply::Unhandled();
		}
		Pointer = static_cast<int32>(Event.GetPointerIndex());
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}

	FReply Move(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		if (Pointer != static_cast<int32>(Event.GetPointerIndex()))
		{
			return FReply::Unhandled();
		}
		Send(EDabdabaPointerPhase::Move, Geometry, Event);
		return FReply::Handled();
	}

	FReply End(const FGeometry& Geometry, const FPointerEvent& Event)
	{
		if (Pointer != static_cast<int32>(Event.GetPointerIndex()))
		{
			return FReply::Unhandled();
		}
		Pointer = INDEX_NONE;
		Send(EDabdabaPointerPhase::Up, Geometry, Event);
		return FReply::Handled().ReleaseMouseCapture();
	}

	bool Send(EDabdabaPointerPhase Phase, const FGeometry& Geometry, const FPointerEvent& Event)
	{
		LastLocal = FVector2f(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()));
		LastSize = FVector2f(Geometry.GetLocalSize());
		return Owner.IsValid() && Owner->OnPointer && Owner->OnPointer(Phase, LastLocal, LastSize);
	}

	TWeakObjectPtr<UDabdabaCanvas> Owner;
	int32 Pointer = INDEX_NONE;
	FVector2f LastLocal = FVector2f::ZeroVector;
	FVector2f LastSize = FVector2f::ZeroVector;
};

TSharedRef<SWidget> UDabdabaCanvas::RebuildWidget()
{
	Slate = SNew(SDabdabaCanvas, this);
	return Slate.ToSharedRef();
}

void UDabdabaCanvas::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Slate.Reset();
}

void UDabdabaCanvas::Repaint()
{
	if (Slate.IsValid())
	{
		Slate->Invalidate(EInvalidateWidgetReason::Paint);
	}
}
