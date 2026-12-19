// Copyright DABDABA. All rights reserved.

#include "World/DabdabaZoneSubsystem.h"

#include "Components/BrushComponent.h"
#include "Core/DabdabaCollision.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "World/DabdabaWorldTypes.h"

#define LOCTEXT_NAMESPACE "DabdabaZones"

ADabdabaZoneVolume::ADabdabaZoneVolume()
{
	if (UBrushComponent* Brush = GetBrushComponent())
	{
		Brush->SetCollisionProfileName(DabdabaCollision::ZoneVolumeProfile);
		Brush->SetGenerateOverlapEvents(false);
	}
}

void ADabdabaZoneVolume::BeginPlay()
{
	Super::BeginPlay();
	if (UDabdabaZoneSubsystem* Zones = GetWorld()->GetSubsystem<UDabdabaZoneSubsystem>())
	{
		Zones->RegisterVolume(this);
	}
}

void ADabdabaZoneVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaZoneSubsystem* Zones = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaZoneSubsystem>() : nullptr)
	{
		Zones->UnregisterVolume(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UDabdabaZoneSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	DisplayNames.Add(EDabdabaZone::None, LOCTEXT("ZoneNone", "Mumbai"));
	DisplayNames.Add(EDabdabaZone::TerminusSquare, LOCTEXT("ZoneTerminus", "Terminus Square"));
	DisplayNames.Add(EDabdabaZone::BazaarLanes, LOCTEXT("ZoneBazaar", "Bazaar Lanes"));
	DisplayNames.Add(EDabdabaZone::ChawlBlocks, LOCTEXT("ZoneChawl", "Chawl Blocks"));
	DisplayNames.Add(EDabdabaZone::SeaFace, LOCTEXT("ZoneSeaFace", "Sea Face"));
	DisplayNames.Add(EDabdabaZone::HarbourDocks, LOCTEXT("ZoneDocks", "Harbour Docks"));
	DisplayNames.Add(EDabdabaZone::BusinessStrip, LOCTEXT("ZoneBusiness", "Business Strip"));
}

void UDabdabaZoneSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	LoadPolygons();
}

void UDabdabaZoneSubsystem::LoadPolygons()
{
	Polygons.Reset();
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	const UDataTable* Table = Content ? Content->GetTable(DabdabaWorldTables::MapZones) : nullptr;
	if (!Table)
	{
		UE_LOG(LogDabdabaZones, Log, TEXT("Zones table not loaded; zones come from placed volumes only."));
		return;
	}
	Table->ForeachRow<FDabdabaZoneRow>(TEXT("LoadPolygons"), [this](const FName& RowName, const FDabdabaZoneRow& Row)
	{
		const EDabdabaZone Zone = FDabdabaWorldStatics::ZoneFromId(Row.Id.IsEmpty() ? RowName.ToString() : Row.Id);
		if (Zone == EDabdabaZone::None)
		{
			UE_LOG(LogDabdabaZones, Warning, TEXT("Zones row '%s' does not match any EDabdabaZone"), *RowName.ToString());
			return;
		}
		if (!Row.DisplayName.IsEmpty())
		{
			DisplayNames.Add(Zone, Row.DisplayName);
		}
		TArray<FVector2D> Points;
		if (!Row.PolygonJson.IsEmpty())
		{
			TArray<TSharedPtr<FJsonValue>> Values;
			const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Row.PolygonJson);
			if (FJsonSerializer::Deserialize(Reader, Values))
			{
				for (const TSharedPtr<FJsonValue>& Value : Values)
				{
					const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
					if (Value->TryGetArray(Pair) && Pair->Num() >= 2)
					{
						Points.Add(FVector2D((*Pair)[0]->AsNumber() * 100.0, (*Pair)[1]->AsNumber() * 100.0));
					}
				}
			}
		}
		for (int32 Index = 0; Index + 1 < Row.Polygon.Num(); Index += 2)
		{
			Points.Add(FVector2D(Row.Polygon[Index] * 100.0, Row.Polygon[Index + 1] * 100.0));
		}
		if (Points.Num() >= 3)
		{
			AddPolygon(Zone, Points);
		}
	});
	UE_LOG(LogDabdabaZones, Log, TEXT("Zones: %d polygons from the Zones table"), Polygons.Num());
}

void UDabdabaZoneSubsystem::AddPolygon(EDabdabaZone Zone, const TArray<FVector2D>& PointsCm)
{
	FZonePolygon& Polygon = Polygons.AddDefaulted_GetRef();
	Polygon.Zone = Zone;
	Polygon.Points = PointsCm;
	Polygon.Bounds = FBox2D(PointsCm);
}

void UDabdabaZoneSubsystem::RegisterVolume(ADabdabaZoneVolume* Volume)
{
	Volumes.AddUnique(Volume);
}

void UDabdabaZoneSubsystem::UnregisterVolume(ADabdabaZoneVolume* Volume)
{
	Volumes.Remove(Volume);
}

bool UDabdabaZoneSubsystem::PolygonContains(const TArray<FVector2D>& Points, const FVector2D& Point)
{
	bool bInside = false;
	for (int32 I = 0, J = Points.Num() - 1; I < Points.Num(); J = I++)
	{
		const FVector2D& A = Points[I];
		const FVector2D& B = Points[J];
		if (((A.Y > Point.Y) != (B.Y > Point.Y)) && (Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X))
		{
			bInside = !bInside;
		}
	}
	return bInside;
}

EDabdabaZone UDabdabaZoneSubsystem::GetZoneAt(const FVector& Location) const
{
	EDabdabaZone Best = EDabdabaZone::None;
	int32 BestPriority = TNumericLimits<int32>::Lowest();
	for (const TWeakObjectPtr<ADabdabaZoneVolume>& Weak : Volumes)
	{
		const ADabdabaZoneVolume* Volume = Weak.Get();
		if (Volume && Volume->Priority > BestPriority && Volume->EncompassesPoint(Location, 0.f, nullptr))
		{
			Best = Volume->Zone;
			BestPriority = Volume->Priority;
		}
	}
	if (Best != EDabdabaZone::None)
	{
		return Best;
	}
	const FVector2D Point(Location.X, Location.Y);
	for (const FZonePolygon& Polygon : Polygons)
	{
		if (Polygon.Bounds.IsInside(Point) && PolygonContains(Polygon.Points, Point))
		{
			return Polygon.Zone;
		}
	}
	return EDabdabaZone::None;
}

FText UDabdabaZoneSubsystem::GetZoneDisplayName(EDabdabaZone Zone) const
{
	if (const FText* Name = DisplayNames.Find(Zone))
	{
		return *Name;
	}
	return StaticEnum<EDabdabaZone>()->GetDisplayNameTextByValue(static_cast<int64>(Zone));
}

const FDabdabaTrafficZoneRow* UDabdabaZoneSubsystem::GetTrafficRow(EDabdabaZone Zone) const
{
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	const UDataTable* Table = Content ? Content->GetTable(DabdabaWorldTables::Zones) : nullptr;
	const FName Id = FDabdabaWorldStatics::ZoneToId(Zone);
	return (Table && !Id.IsNone()) ? Table->FindRow<FDabdabaTrafficZoneRow>(Id, TEXT("GetTrafficRow"), false) : nullptr;
}

float UDabdabaZoneSubsystem::GetSpeedLimitKmh(EDabdabaZone Zone) const
{
	if (const FDabdabaTrafficZoneRow* Row = GetTrafficRow(Zone))
	{
		return Row->SpeedLimitKmh;
	}
	return FDabdabaWorldStatics::GetSettings(this).DefaultCitySpeedKmh;
}

void UDabdabaZoneSubsystem::UpdateLocalZone(const FVector& ViewLocation)
{
	const EDabdabaZone NewZone = GetZoneAt(ViewLocation);
	if (NewZone != LocalZone)
	{
		const EDabdabaZone OldZone = LocalZone;
		LocalZone = NewZone;
		OnLocalZoneChanged.Broadcast(OldZone, NewZone);
	}
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaZonesWhereCommand(
	TEXT("Dabdaba.Zones.Where"),
	TEXT("Dabdaba.Zones.Where <x> <y> <z>: prints the zone and speed limit at a world position (cm)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UDabdabaZoneSubsystem* Zones = World ? World->GetSubsystem<UDabdabaZoneSubsystem>() : nullptr;
		if (!Zones || Args.Num() < 3)
		{
			return;
		}
		const FVector Location(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]));
		const EDabdabaZone Zone = Zones->GetZoneAt(Location);
		UE_LOG(LogDabdabaZones, Display, TEXT("%s: %s, limit %.0f km/h"), *Location.ToString(), *Zones->GetZoneDisplayName(Zone).ToString(), Zones->GetSpeedLimitKmh(Zone));
	}));
#endif

#undef LOCTEXT_NAMESPACE
