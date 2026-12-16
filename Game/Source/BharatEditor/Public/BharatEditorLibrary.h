// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "BharatEditorLibrary.generated.h"

class ALandscape;
class AVolume;
class UStaticMesh;

/** One registered content table, for bharat_import_data.py (docs/dev/CONTRACTS.md section 2). */
USTRUCT(BlueprintType)
struct BHARATEDITOR_API FBharatContentTableInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Bharat|Editor")
	FString TableId;

	UPROPERTY(BlueprintReadOnly, Category = "Bharat|Editor")
	FString FileName;

	/** Object path of the row struct, for example /Script/Bharat.BharatPriceRow. */
	UPROPERTY(BlueprintReadOnly, Category = "Bharat|Editor")
	FString RowStructPath;
};

/** One mesh section parsed from a map pipeline mesh JSON (Tools/MapPipeline/mappipeline/meshkit.py). */
struct BHARATEDITOR_API FBharatMeshSection
{
	FString Material;
	TArray<FVector3f> Positions;
	TArray<FVector3f> Normals;
	TArray<FVector2f> UVs;
	TArray<int32> Triangles;
};

/**
 * C++ helpers for the editor Python import scripts. Each is BlueprintCallable so Python sees it as
 * unreal.BharatEditorLibrary.<snake_case_name>. All paths are long package paths (/Game/...).
 */
UCLASS()
class BHARATEDITOR_API UBharatEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Every table registered with BHARAT_REGISTER_CONTENT_TABLE, with its row struct. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Editor")
	static TArray<FBharatContentTableInfo> GetContentTableRegistrations();

	/**
	 * Builds (or rebuilds) a static mesh asset from a pipeline mesh JSON. MaterialPaths maps section names
	 * (road_asphalt, bld_roof, ...) to material assets; unknown sections get FallbackMaterial. Collision uses the
	 * render mesh (complex as simple) so cars drive on roads and players walk on roofs.
	 */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Editor")
	static UStaticMesh* BuildStaticMeshFromJson(const FString& MeshJsonPath, const FString& AssetPath, const TMap<FString, FString>& MaterialPaths,
		const FString& FallbackMaterial, FString& OutError);

	/**
	 * Imports the region heightmap written by the terrain stage (export/terrain/terrain.json + region_heightmap.r16) as one
	 * landscape with one 255-quad component per 256 m tile, split into World Partition streaming proxies of one component.
	 */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Editor")
	static ALandscape* ImportLandscapeFromTerrainJson(UWorld* World, const FString& TerrainJsonPath, const FString& MaterialPath, FString& OutError);

	/** Spawns an actor holding one hierarchical instanced mesh component with these instances (world space). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Editor")
	static AActor* SpawnInstancedMeshActor(UWorld* World, const FString& ActorLabel, const FString& MeshPath, const TArray<FTransform>& Transforms,
		const FName FolderPath, FString& OutError);

	/**
	 * Spawns a volume of VolumeClass whose brush is a vertical prism over a simple polygon (world XY, cm) from ZMin to ZMax.
	 * Triangles triangulate the polygon (indices into Polygon, three per triangle) and form the caps, so non-convex zones work.
	 */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Editor")
	static AVolume* SpawnPrismVolume(UWorld* World, TSubclassOf<AVolume> VolumeClass, const TArray<FVector2D>& Polygon, const TArray<int32>& Triangles,
		float ZMin, float ZMax, const FString& ActorLabel, FString& OutError);

	/** Creates or refreshes a String Table asset from a Key,SourceString CSV (map attribution strings). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Editor")
	static bool ImportStringTableCsv(const FString& AssetPath, const FString& CsvPath, FString& OutError);

	/** Tools/MapPipeline/build/<RegionId>/export, resolved from the project folder. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Editor")
	static FString GetPipelineExportDir(const FString& RegionId);

	/** Parses mesh JSON text; exposed for tests. Validates array lengths and triangle indices. */
	static bool ParseMeshJson(const FString& JsonText, TArray<FBharatMeshSection>& OutSections, FString& OutError);

	/** Reads an Unreal .r16 heightmap (little-endian uint16); exposed for tests. */
	static bool ReadR16(const FString& Path, int32 Width, int32 Height, TArray<uint16>& OutHeights, FString& OutError);
};
