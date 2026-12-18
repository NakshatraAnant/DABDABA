// See BharatMapApp.h.

#include "UI/Apps/BharatMapApp.h"

#include "Character/BharatCharacter.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UI/BharatMapSubsystem.h"
#include "UI/BharatUIManager.h"
#include "World/BharatZoneSubsystem.h"

namespace
{
	constexpr float TapSlop = 8.f;
	constexpr float PlaceTapRadius = 22.f;
}

void UBharatMapApp::OnShown()
{
	bCentred = false;
	// Whatever opened the map may name a place to look for.
	if (!Argument.IsEmpty())
	{
		Query = Argument;
	}
}

void UBharatMapApp::Zoom(float Factor)
{
	CmPerUnit = FMath::Clamp(CmPerUnit * Factor, MinCmPerUnit, MaxCmPerUnit);
	if (Canvas)
	{
		Canvas->Repaint();
	}
}

UWidget* UBharatMapApp::Build(const FBharatUI& UI)
{
	UWorld* World = GetWorld();
	UBharatMapSubsystem* Map = World ? World->GetSubsystem<UBharatMapSubsystem>() : nullptr;
	const APlayerController* Controller = GetOwningPlayer();
	const AActor* View = Controller ? Controller->GetViewTarget() : nullptr;
	if (!bCentred && View)
	{
		CentreCm = FVector2D(View->GetActorLocation());
		bCentred = true;
	}

	TArray<FBharatItem> Left = {
		UI.Row({ FBharatItem(UI.Heading(BharatText::Get(TEXT("App.Map.Title")), 30.f), 1.f), UI.IconButton(EBharatShape::Cross, [this]() { Close(); }) }) };
	UBharatInput* Search = UI.Input(BharatText::Get(TEXT("Map.Search")), Query, [this](const FString& Text) { Query = Text; }, 60);
	Search->OnSubmit = [this](const FString& Text) { Query = Text; Redraw(); };
	Left.Add(Search);
	if (Map && View && !Query.TrimStartAndEnd().IsEmpty())
	{
		const TArray<FBharatMapPlace> Found = Map->Search(Query, View->GetActorLocation(), 8);
		for (const FBharatMapPlace& Place : Found)
		{
			const FText Name = Place.Name;
			const FVector At = Place.Location;
			Left.Add(UI.Tappable(UI.Row({ FBharatItem(UI.Icon(UBharatMapSubsystem::ShapeFor(Place.Kind), UBharatMapSubsystem::ColourFor(Place.Kind), 14.f), 0.f, HAlign_Center, VAlign_Center), FBharatItem(UI.Small(Name, EBharatUIColour::Paper), 1.f) }, 6.f),
				[this, Name, At]() { Picked = Name; PickedAt = At; bPicked = true; CentreCm = FVector2D(At); Redraw(); }));
		}
		if (Found.Num() == 0)
		{
			Left.Add(UI.Small(BharatText::Get(TEXT("Map.NothingFound"))));
		}
	}
	Left.Add(UI.Section(BharatText::Get(TEXT("Map.Legend")), EBharatUIColour::Muted));
	for (const EBharatMapMarker Kind : { EBharatMapMarker::Job, EBharatMapMarker::Shop, EBharatMapMarker::Police, EBharatMapMarker::GangTurf, EBharatMapMarker::SafeZone, EBharatMapMarker::Heritage })
	{
		Left.Add(UI.Row({ FBharatItem(UI.Icon(UBharatMapSubsystem::ShapeFor(Kind), UBharatMapSubsystem::ColourFor(Kind), 15.f), 0.f, HAlign_Center, VAlign_Center), FBharatItem(UI.Text(BharatText::Get(UBharatMapSubsystem::LabelKeyFor(Kind))), 1.f) }, 8.f));
	}
	TArray<FBharatItem> Side = { FBharatItem(MainScroll(UI, UI.Column(Left, 6.f)), 1.f) };
	if (bPicked)
	{
		Side.Add(UI.Button(BharatText::Format(TEXT("Map.SetGps"), Picked), [this]()
		{
			if (UBharatMapSubsystem* Each = GetWorld() ? GetWorld()->GetSubsystem<UBharatMapSubsystem>() : nullptr)
			{
				Each->SetDestination(Picked, PickedAt);
				bPicked = false;
				Redraw();
			}
		}, EBharatButtonStyle::Primary));
	}
	else if (Map && Map->HasDestination())
	{
		Side.Add(UI.Small(BharatText::Format(TEXT("Map.Route"), Map->GetDestinationName(), FMath::RoundToInt(Map->GetRouteLengthM())), EBharatUIColour::Saffron, true));
		Side.Add(UI.Button(BharatText::Get(TEXT("Map.ClearGps")), [this]()
		{
			if (UBharatMapSubsystem* Each = GetWorld() ? GetWorld()->GetSubsystem<UBharatMapSubsystem>() : nullptr)
			{
				Each->ClearDestination();
				Redraw();
			}
		}));
	}

	Canvas = UI.Canvas(FVector2D(600.0, 360.0), [this](FBharatPainter& P)
	{
		ViewSize = P.Size();
		P.Box(FVector2f::ZeroVector, P.Size(), 0.f, UBharatUIStyle::Colour(EBharatUIColour::MapGround));
		P.NextLayer();
		const UWorld* Each = GetWorld();
		const UBharatMapSubsystem* Source = Each ? Each->GetSubsystem<UBharatMapSubsystem>() : nullptr;
		if (!Source)
		{
			return;
		}
		FBharatMapView Window;
		Window.CentreCm = CentreCm;
		Window.CmPerUnit = CmPerUnit;
		Source->Draw(P, Window, true);
		P.NextLayer();
		const APlayerController* Owner = GetOwningPlayer();
		const AActor* Me = Owner ? Owner->GetViewTarget() : nullptr;
		if (Me)
		{
			P.PlayerArrow(Window.ToLocal(FVector2D(Me->GetActorLocation()), P.Size()), static_cast<float>(Me->GetActorRotation().Yaw), 11.f, UBharatUIStyle::Colour(EBharatUIColour::Paper));
		}
		if (bPicked)
		{
			P.Ring(Window.ToLocal(FVector2D(PickedAt), P.Size()), 14.f, UBharatUIStyle::Colour(EBharatUIColour::Saffron), 3.f);
		}
	});
	Canvas->SetVisibility(ESlateVisibility::Visible);
	Canvas->SetClipping(EWidgetClipping::ClipToBounds);
	Canvas->OnPointer = [this](EBharatPointerPhase Phase, const FVector2f& Local, const FVector2f& Size)
	{
		if (Phase == EBharatPointerPhase::Down)
		{
			DragFrom = Local;
		}
		else if (Phase == EBharatPointerPhase::Move)
		{
			CentreCm -= FVector2D(Local - DragLast) * CmPerUnit;
			if (Canvas)
			{
				Canvas->Repaint();
			}
		}
		else if ((Local - DragFrom).Size() < TapSlop)
		{
			// A tap picks the marker under the finger, or the spot itself.
			FBharatMapView Window;
			Window.CentreCm = CentreCm;
			Window.CmPerUnit = CmPerUnit;
			const FVector2D World2D = Window.ToWorld(Local, Size);
			PickedAt = FVector(World2D, 0.0);
			Picked = BharatText::Get(TEXT("Map.ThisSpot"));
			if (const UBharatMapSubsystem* Source = GetWorld() ? GetWorld()->GetSubsystem<UBharatMapSubsystem>() : nullptr)
			{
				float Nearest = PlaceTapRadius;
				for (const FBharatMapPlace& Place : Source->GetPlaces())
				{
					const float Distance = (Window.ToLocal(FVector2D(Place.Location), Size) - Local).Size();
					if (Distance < Nearest)
					{
						Nearest = Distance;
						Picked = Place.Name;
						PickedAt = Place.Location;
					}
				}
			}
			bPicked = true;
			Redraw();
		}
		DragLast = Local;
		return true;
	};
	UCanvasPanel* Right = UI.Panel();
	FBharatUI::PlaceFull(Right, Canvas, 0);
	const UBharatZoneSubsystem* Zones = World && World->IsGameWorld() ? World->GetSubsystem<UBharatZoneSubsystem>() : nullptr;
	if (Zones)
	{
		FBharatUI::Place(Right, UI.Box(UI.Small(BharatText::Format(TEXT("Map.YouAreHere"), Zones->GetZoneDisplayName(Zones->GetLocalZone())), EBharatUIColour::Paper, true), EBharatUIColour::Panel, 8.f, FMargin(10.f, 5.f)), FVector2D(0, 0), FVector2D(0, 0), FVector2D(12, 12), FVector2D::ZeroVector, 2);
	}
	// ODbL: the credit is on the map itself, at every zoom.
	FBharatUI::Place(Right, UI.Box(UI.Small(BharatText::MapCredit(), EBharatUIColour::Paper), EBharatUIColour::Panel, 6.f, FMargin(8.f, 3.f)), FVector2D(1, 1), FVector2D(1, 1), FVector2D(-10, -10), FVector2D::ZeroVector, 2);
	FBharatUI::Place(Right, UI.Column({
		UI.Button(BharatText::Get(TEXT("Map.ZoomIn")), [this]() { Zoom(0.7f); }, EBharatButtonStyle::HudSolid),
		UI.Button(BharatText::Get(TEXT("Map.ZoomOut")), [this]() { Zoom(1.4f); }, EBharatButtonStyle::HudSolid),
		UI.Button(BharatText::Get(TEXT("Map.Me")), [this]() { bCentred = false; Redraw(); }, EBharatButtonStyle::HudSolid) }, 6.f), FVector2D(1, 0), FVector2D(1, 0), FVector2D(-10, 10), FVector2D::ZeroVector, 2);
	return UI.Row({ FBharatItem(UI.Sized(UI.Box(UI.Column(Side), EBharatUIColour::Panel, 0.f, FMargin(14.f, 12.f)), 226.f)), FBharatItem(Right, 1.f) }, 0.f);
}

void UBharatMapApp::Poll()
{
	UWorld* World = GetWorld();
	if (UBharatMapSubsystem* Map = World && World->IsGameWorld() ? World->GetSubsystem<UBharatMapSubsystem>() : nullptr)
	{
		Map->Update(CentreCm, ViewSize.Size() * 0.5f * CmPerUnit);
	}
	if (Canvas)
	{
		Canvas->Repaint();
	}
}
