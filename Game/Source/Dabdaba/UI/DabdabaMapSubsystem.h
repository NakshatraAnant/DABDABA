// What the minimap and the Map app draw: roads, areas, places and the GPS route.

#pragma once

#include "Core/DabdabaTypes.h"
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UI/DabdabaCanvas.h"
#include "DabdabaMapSubsystem.generated.h"

struct FDabdabaRoadLane;

UENUM(BlueprintType)
enum class EDabdabaMapMarker : uint8
{
	Job,
	Shop,
	Police,
	GangTurf,
	SafeZone,
	Heritage
};

USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaMapPlace
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Map") FString Id;
	UPROPERTY(BlueprintReadOnly, Category = "Map") FText Name;
	UPROPERTY(BlueprintReadOnly, Category = "Map") EDabdabaMapMarker Kind = EDabdabaMapMarker::Shop;
	UPROPERTY(BlueprintReadOnly, Category = "Map") FVector Location = FVector::ZeroVector;
};

/** One road as drawn on the map, in world centimetres. X is east and Y is south, so it maps straight to the screen. */
struct FDabdabaMapRoad
{
	TArray<FVector2f> Points;
	float WidthM = 4.f;
	bool bOneWay = false;
};

/** What part of the world a map shows. */
struct FDabdabaMapView
{
	FVector2D CentreCm = FVector2D::ZeroVector;
	float CmPerUnit = 150.f;
	/** Above 0, everything is cut to a circle of this radius, for the minimap. */
	float ClipRadius = 0.f;

	FVector2f ToLocal(const FVector2D& WorldCm, const FVector2f& Size) const
	{
		return Size * 0.5f + FVector2f((WorldCm - CentreCm) / CmPerUnit);
	}
	FVector2D ToWorld(const FVector2f& Local, const FVector2f& Size) const
	{
		return CentreCm + FVector2D(Local - Size * 0.5f) * CmPerUnit;
	}
};

/**
 * The map of the city only. It draws roads and places from OpenStreetMap tiles; it has no layer for borders of any
 * kind, and India's national boundary is never drawn (CLAUDE.md, "Legal rules").
 */
UCLASS()
class DABDABA_API UDabdabaMapSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	/** Loads a few more road tiles and notes the places near the player. Called by the HUD and the Map app. */
	void Update(const FVector2D& CentreCm, float RadiusCm);

	const TArray<FDabdabaMapPlace>& GetPlaces() const { return Places; }
	TArray<FDabdabaMapPlace> Search(const FString& Text, const FVector& From, int32 MaxResults) const;

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Map")
	void SetDestination(const FText& Name, const FVector& Location);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Map")
	void ClearDestination();

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Map")
	bool HasDestination() const { return bHasDestination; }

	const FText& GetDestinationName() const { return DestinationName; }
	const FVector& GetDestination() const { return Destination; }

	/** Works the route out again when the player has left it. */
	void UpdateRoute(const FVector& From);
	float GetRouteLengthM() const;

	void Draw(FDabdabaPainter& Painter, const FDabdabaMapView& View, bool bDetailed) const;

	static EDabdabaShape ShapeFor(EDabdabaMapMarker Kind);
	static EDabdabaUIColour ColourFor(EDabdabaMapMarker Kind);
	static const TCHAR* LabelKeyFor(EDabdabaMapMarker Kind);

	/** Shortest way along roads whose ends meet, starting and ending at the nearest points. Empty when none is found. */
	static TArray<FVector2f> FindRoute(const TArray<FDabdabaMapRoad>& Roads, const FVector2f& From, const FVector2f& To);

	/** The part of segment A-B inside a circle. False when it lies outside. */
	static bool ClipToCircle(FVector2f& A, FVector2f& B, const FVector2f& Centre, float Radius);

private:
	struct FTileRoads
	{
		TArray<FDabdabaMapRoad> Roads;
	};
	struct FArea
	{
		EDabdabaZone Zone = EDabdabaZone::None;
		FVector2D Centre = FVector2D::ZeroVector;
		int32 Samples = 0;
	};

	void LoadTile(const FIntPoint& Coord);
	void NotePlaces();
	void NoteAreas();
	void DrawLine(FDabdabaPainter& Painter, const FDabdabaMapView& View, const TArray<FVector2f>& WorldPoints, const FLinearColor& Colour, float Width) const;

	TMap<FIntPoint, FTileRoads> Tiles;
	TArray<FDabdabaMapPlace> Places;
	TSet<FString> PlaceIds;
	TArray<FArea> Areas;
	FVector2D AreasCentre = FVector2D(UE_MAX_FLT, UE_MAX_FLT);
	double NextPlaces = 0.0;

	bool bHasDestination = false;
	FText DestinationName;
	FVector Destination = FVector::ZeroVector;
	TArray<FVector2f> Route;
	FVector2f RoutedFrom = FVector2f::ZeroVector;
	int32 RoutedTiles = 0;
};
