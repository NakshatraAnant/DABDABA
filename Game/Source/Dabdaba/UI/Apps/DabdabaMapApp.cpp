// See DabdabaMapApp.h.

#include "UI/Apps/DabdabaMapApp.h"

#include "Character/DabdabaCharacter.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UI/DabdabaMapSubsystem.h"
#include "UI/DabdabaUIManager.h"
#include "World/DabdabaZoneSubsystem.h"

namespace
{
	constexpr float TapSlop = 8.f;
	constexpr float PlaceTapRadius = 22.f;
}

void UDabdabaMapApp::OnShown()
{
	bCentred = false;
	// Whatever opened the map may name a place to look for.
	if (!Argument.IsEmpty())
	{
		Query = Argument;
	}
}

void UDabdabaMapApp::Zoom(float Factor)
{
	CmPerUnit = FMath::Clamp(CmPerUnit * Factor, MinCmPerUnit, MaxCmPerUnit);
	if (Canvas)
	{
		Canvas->Repaint();
	}
}

UWidget* UDabdabaMapApp::Build(const FDabdabaUI& UI)
{
	UWorld* World = GetWorld();
	UDabdabaMapSubsystem* Map = World ? World->GetSubsystem<UDabdabaMapSubsystem>() : nullptr;
	const APlayerController* Controller = GetOwningPlayer();
	const AActor* View = Controller ? Controller->GetViewTarget() : nullptr;
	if (!bCentred && View)
	{
		CentreCm = FVector2D(View->GetActorLocation());
		bCentred = true;
	}

	TArray<FDabdabaItem> Left = {
		UI.Row({ FDabdabaItem(UI.Heading(DabdabaText::Get(TEXT("App.Map.Title")), 30.f), 1.f), UI.IconButton(EDabdabaShape::Cross, [this]() { Close(); }) }) };
	UDabdabaInput* Search = UI.Input(DabdabaText::Get(TEXT("Map.Search")), Query, [this](const FString& Text) { Query = Text; }, 60);
	Search->OnSubmit = [this](const FString& Text) { Query = Text; Redraw(); };
	Left.Add(Search);
	if (Map && View && !Query.TrimStartAndEnd().IsEmpty())
	{
		const TArray<FDabdabaMapPlace> Found = Map->Search(Query, View->GetActorLocation(), 8);
		for (const FDabdabaMapPlace& Place : Found)
		{
			const FText Name = Place.Name;
			const FVector At = Place.Location;
			Left.Add(UI.Tappable(UI.Row({ FDabdabaItem(UI.Icon(UDabdabaMapSubsystem::ShapeFor(Place.Kind), UDabdabaMapSubsystem::ColourFor(Place.Kind), 14.f), 0.f, HAlign_Center, VAlign_Center), FDabdabaItem(UI.Small(Name, EDabdabaUIColour::Paper), 1.f) }, 6.f),
				[this, Name, At]() { Picked = Name; PickedAt = At; bPicked = true; CentreCm = FVector2D(At); Redraw(); }));
		}
		if (Found.Num() == 0)
		{
			Left.Add(UI.Small(DabdabaText::Get(TEXT("Map.NothingFound"))));
		}
	}
	Left.Add(UI.Section(DabdabaText::Get(TEXT("Map.Legend")), EDabdabaUIColour::Muted));
	for (const EDabdabaMapMarker Kind : { EDabdabaMapMarker::Job, EDabdabaMapMarker::Shop, EDabdabaMapMarker::Police, EDabdabaMapMarker::GangTurf, EDabdabaMapMarker::SafeZone, EDabdabaMapMarker::Heritage })
	{
		Left.Add(UI.Row({ FDabdabaItem(UI.Icon(UDabdabaMapSubsystem::ShapeFor(Kind), UDabdabaMapSubsystem::ColourFor(Kind), 15.f), 0.f, HAlign_Center, VAlign_Center), FDabdabaItem(UI.Text(DabdabaText::Get(UDabdabaMapSubsystem::LabelKeyFor(Kind))), 1.f) }, 8.f));
	}
	TArray<FDabdabaItem> Side = { FDabdabaItem(MainScroll(UI, UI.Column(Left, 6.f)), 1.f) };
	if (bPicked)
	{
		Side.Add(UI.Button(DabdabaText::Format(TEXT("Map.SetGps"), Picked), [this]()
		{
			if (UDabdabaMapSubsystem* Each = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaMapSubsystem>() : nullptr)
			{
				Each->SetDestination(Picked, PickedAt);
				bPicked = false;
				Redraw();
			}
		}, EDabdabaButtonStyle::Primary));
	}
	else if (Map && Map->HasDestination())
	{
		Side.Add(UI.Small(DabdabaText::Format(TEXT("Map.Route"), Map->GetDestinationName(), FMath::RoundToInt(Map->GetRouteLengthM())), EDabdabaUIColour::Saffron, true));
		Side.Add(UI.Button(DabdabaText::Get(TEXT("Map.ClearGps")), [this]()
		{
			if (UDabdabaMapSubsystem* Each = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaMapSubsystem>() : nullptr)
			{
				Each->ClearDestination();
				Redraw();
			}
		}));
	}

	Canvas = UI.Canvas(FVector2D(600.0, 360.0), [this](FDabdabaPainter& P)
	{
		ViewSize = P.Size();
		P.Box(FVector2f::ZeroVector, P.Size(), 0.f, UDabdabaUIStyle::Colour(EDabdabaUIColour::MapGround));
		P.NextLayer();
		const UWorld* Each = GetWorld();
		const UDabdabaMapSubsystem* Source = Each ? Each->GetSubsystem<UDabdabaMapSubsystem>() : nullptr;
		if (!Source)
		{
			return;
		}
		FDabdabaMapView Window;
		Window.CentreCm = CentreCm;
		Window.CmPerUnit = CmPerUnit;
		Source->Draw(P, Window, true);
		P.NextLayer();
		const APlayerController* Owner = GetOwningPlayer();
		const AActor* Me = Owner ? Owner->GetViewTarget() : nullptr;
		if (Me)
		{
			P.PlayerArrow(Window.ToLocal(FVector2D(Me->GetActorLocation()), P.Size()), static_cast<float>(Me->GetActorRotation().Yaw), 11.f, UDabdabaUIStyle::Colour(EDabdabaUIColour::Paper));
		}
		if (bPicked)
		{
			P.Ring(Window.ToLocal(FVector2D(PickedAt), P.Size()), 14.f, UDabdabaUIStyle::Colour(EDabdabaUIColour::Saffron), 3.f);
		}
	});
	Canvas->SetVisibility(ESlateVisibility::Visible);
	Canvas->SetClipping(EWidgetClipping::ClipToBounds);
	Canvas->OnPointer = [this](EDabdabaPointerPhase Phase, const FVector2f& Local, const FVector2f& Size)
	{
		if (Phase == EDabdabaPointerPhase::Down)
		{
			DragFrom = Local;
		}
		else if (Phase == EDabdabaPointerPhase::Move)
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
			FDabdabaMapView Window;
			Window.CentreCm = CentreCm;
			Window.CmPerUnit = CmPerUnit;
			const FVector2D World2D = Window.ToWorld(Local, Size);
			PickedAt = FVector(World2D, 0.0);
			Picked = DabdabaText::Get(TEXT("Map.ThisSpot"));
			if (const UDabdabaMapSubsystem* Source = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaMapSubsystem>() : nullptr)
			{
				float Nearest = PlaceTapRadius;
				for (const FDabdabaMapPlace& Place : Source->GetPlaces())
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
	FDabdabaUI::PlaceFull(Right, Canvas, 0);
	const UDabdabaZoneSubsystem* Zones = World && World->IsGameWorld() ? World->GetSubsystem<UDabdabaZoneSubsystem>() : nullptr;
	if (Zones)
	{
		FDabdabaUI::Place(Right, UI.Box(UI.Small(DabdabaText::Format(TEXT("Map.YouAreHere"), Zones->GetZoneDisplayName(Zones->GetLocalZone())), EDabdabaUIColour::Paper, true), EDabdabaUIColour::Panel, 8.f, FMargin(10.f, 5.f)), FVector2D(0, 0), FVector2D(0, 0), FVector2D(12, 12), FVector2D::ZeroVector, 2);
	}
	// ODbL: the credit is on the map itself, at every zoom.
	FDabdabaUI::Place(Right, UI.Box(UI.Small(DabdabaText::MapCredit(), EDabdabaUIColour::Paper), EDabdabaUIColour::Panel, 6.f, FMargin(8.f, 3.f)), FVector2D(1, 1), FVector2D(1, 1), FVector2D(-10, -10), FVector2D::ZeroVector, 2);
	FDabdabaUI::Place(Right, UI.Column({
		UI.Button(DabdabaText::Get(TEXT("Map.ZoomIn")), [this]() { Zoom(0.7f); }, EDabdabaButtonStyle::HudSolid),
		UI.Button(DabdabaText::Get(TEXT("Map.ZoomOut")), [this]() { Zoom(1.4f); }, EDabdabaButtonStyle::HudSolid),
		UI.Button(DabdabaText::Get(TEXT("Map.Me")), [this]() { bCentred = false; Redraw(); }, EDabdabaButtonStyle::HudSolid) }, 6.f), FVector2D(1, 0), FVector2D(1, 0), FVector2D(-10, 10), FVector2D::ZeroVector, 2);
	return UI.Row({ FDabdabaItem(UI.Sized(UI.Box(UI.Column(Side), EDabdabaUIColour::Panel, 0.f, FMargin(14.f, 12.f)), 226.f)), FDabdabaItem(Right, 1.f) }, 0.f);
}

void UDabdabaMapApp::Poll()
{
	UWorld* World = GetWorld();
	if (UDabdabaMapSubsystem* Map = World && World->IsGameWorld() ? World->GetSubsystem<UDabdabaMapSubsystem>() : nullptr)
	{
		Map->Update(CentreCm, ViewSize.Size() * 0.5f * CmPerUnit);
	}
	if (Canvas)
	{
		Canvas->Repaint();
	}
}
