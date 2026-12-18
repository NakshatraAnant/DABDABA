// Copyright [Working title]. All rights reserved.

#include "World/BharatZoneSubsystem.h"

#include "Components/BrushComponent.h"
#include "Core/BharatCollision.h"
#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "World/BharatWorldTypes.h"

#define LOCTEXT_NAMESPACE "BharatZones"

ABharatZoneVolume::ABharatZoneVolume()
{
	if (UBrushComponent* Brush = GetBrushComponent())
	{
		Brush->SetCollisionProfileName(BharatCollision::ZoneVolumeProfile);
		Brush->SetGenerateOverlapEvents(false);
	}
}

void ABharatZoneVolume::BeginPlay()
{
	Super::BeginPlay();
	if (UBharatZoneSubsystem* Zones = GetWorld()->GetSubsystem<UBharatZoneSubsystem>())
	{
		Zones->RegisterVolume(this);
	}
}

void ABharatZoneVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBharatZoneSubsystem* Zones = GetWorld() ? GetWorld()->GetSubsystem<UBharatZoneSubsystem>() : nullptr)
	{
		Zones->UnregisterVolume(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UBharatZoneSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	DisplayNames.Add(EBharatZone::None, LOCTEXT("ZoneNone", "Mumbai"));
	DisplayNames.Add(EBharatZone::TerminusSquare, LOCTEXT("ZoneTerminus", "Terminus Square"));
	DisplayNames.Add(EBharatZone::BazaarLanes, LOCTEXT("ZoneBazaar", "Bazaar Lanes"));
	DisplayNames.Add(EBharatZone::ChawlBlocks, LOCTEXT("ZoneChawl", "Chawl Blocks"));
	DisplayNames.Add(EBharatZone::SeaFace, LOCTEXT("ZoneSeaFace", "Sea Face"));
	DisplayNames.Add(EBharatZone::HarbourDocks, LOCTEXT("ZoneDocks", "Harbour Docks"));
	DisplayNames.Add(EBharatZone::BusinessStrip, LOCTEXT("ZoneBusiness", "Business Strip"));
}

void UBharatZoneSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	LoadPolygons();
}

void UBharatZoneSubsystem::LoadPolygons()
{
	Polygons.Reset();
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	const UDataTable* Table = Content ? Content->GetTable(BharatWorldTables::MapZones) : nullptr;
	if (!Table)
	{
		UE_LOG(LogBharatZones, Log, TEXT("Zones table not loaded; zones come from placed volumes only."));
		return;
	}
	Table->ForeachRow<FBharatZoneRow>(TEXT("LoadPolygons"), [this](const FName& RowName, const FBharatZoneRow& Row)
	{
		const EBharatZone Zone = FBharatWorldStatics::ZoneFromId(Row.Id.IsEmpty() ? RowName.ToString() : Row.Id);
		if (Zone == EBharatZone::None)
		{
			UE_LOG(LogBharatZones, Warning, TEXT("Zones row '%s' does not match any EBharatZone"), *RowName.ToString());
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
	UE_LOG(LogBharatZones, Log, TEXT("Zones: %d polygons from the Zones table"), Polygons.Num());
}

void UBharatZoneSubsystem::AddPolygon(EBharatZone Zone, const TArray<FVector2D>& PointsCm)
{
	FZonePolygon& Polygon = Polygons.AddDefaulted_GetRef();
	Polygon.Zone = Zone;
	Polygon.Points = PointsCm;
	Polygon.Bounds = FBox2D(PointsCm);
}

void UBharatZoneSubsystem::RegisterVolume(ABharatZoneVolume* Volume)
{
	Volumes.AddUnique(Volume);
}

void UBharatZoneSubsystem::UnregisterVolume(ABharatZoneVolume* Volume)
{
	Volumes.Remove(Volume);
}

bool UBharatZoneSubsystem::PolygonContains(const TArray<FVector2D>& Points, const FVector2D& Point)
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

EBharatZone UBharatZoneSubsystem::GetZoneAt(const FVector& Location) const
{
	EBharatZone Best = EBharatZone::None;
	int32 BestPriority = TNumericLimits<int32>::Lowest();
	for (const TWeakObjectPtr<ABharatZoneVolume>& Weak : Volumes)
	{
		const ABharatZoneVolume* Volume = Weak.Get();
		if (Volume && Volume->Priority > BestPriority && Volume->EncompassesPoint(Location, 0.f, nullptr))
		{
			Best = Volume->Zone;
			BestPriority = Volume->Priority;
		}
	}
	if (Best != EBharatZone::None)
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
	return EBharatZone::None;
}

FText UBharatZoneSubsystem::GetZoneDisplayName(EBharatZone Zone) const
{
	if (const FText* Name = DisplayNames.Find(Zone))
	{
		return *Name;
	}
	return StaticEnum<EBharatZone>()->GetDisplayNameTextByValue(static_cast<int64>(Zone));
}

const FBharatTrafficZoneRow* UBharatZoneSubsystem::GetTrafficRow(EBharatZone Zone) const
{
	const UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	const UBharatContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	const UDataTable* Table = Content ? Content->GetTable(BharatWorldTables::Zones) : nullptr;
	const FName Id = FBharatWorldStatics::ZoneToId(Zone);
	return (Table && !Id.IsNone()) ? Table->FindRow<FBharatTrafficZoneRow>(Id, TEXT("GetTrafficRow"), false) : nullptr;
}

float UBharatZoneSubsystem::GetSpeedLimitKmh(EBharatZone Zone) const
{
	if (const FBharatTrafficZoneRow* Row = GetTrafficRow(Zone))
	{
		return Row->SpeedLimitKmh;
	}
	return FBharatWorldStatics::GetSettings(this).DefaultCitySpeedKmh;
}

void UBharatZoneSubsystem::UpdateLocalZone(const FVector& ViewLocation)
{
	const EBharatZone NewZone = GetZoneAt(ViewLocation);
	if (NewZone != LocalZone)
	{
		const EBharatZone OldZone = LocalZone;
		LocalZone = NewZone;
		OnLocalZoneChanged.Broadcast(OldZone, NewZone);
	}
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatZonesWhereCommand(
	TEXT("Bharat.Zones.Where"),
	TEXT("Bharat.Zones.Where <x> <y> <z>: prints the zone and speed limit at a world position (cm)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UBharatZoneSubsystem* Zones = World ? World->GetSubsystem<UBharatZoneSubsystem>() : nullptr;
		if (!Zones || Args.Num() < 3)
		{
			return;
		}
		const FVector Location(FCString::Atod(*Args[0]), FCString::Atod(*Args[1]), FCString::Atod(*Args[2]));
		const EBharatZone Zone = Zones->GetZoneAt(Location);
		UE_LOG(LogBharatZones, Display, TEXT("%s: %s, limit %.0f km/h"), *Location.ToString(), *Zones->GetZoneDisplayName(Zone).ToString(), Zones->GetSpeedLimitKmh(Zone));
	}));
#endif

#undef LOCTEXT_NAMESPACE
