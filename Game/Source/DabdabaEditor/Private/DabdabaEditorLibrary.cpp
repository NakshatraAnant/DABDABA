// Copyright DABDABA. All rights reserved.

#include "DabdabaEditorLibrary.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "ActorFactories/ActorFactory.h"
#include "DabdabaEditorModule.h"
#include "DabdabaPrismBrushBuilder.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Volume.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "LandscapeSubsystem.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DabdabaEditorLibrary
{
	bool SplitAssetPath(const FString& AssetPath, FString& OutPackage, FString& OutName)
	{
		// Accepts /Game/Dir/Name or /Game/Dir/Name.Name
		FString Path = AssetPath;
		int32 Dot = INDEX_NONE;
		if (Path.FindChar(TEXT('.'), Dot))
		{
			Path.LeftInline(Dot);
		}
		if (!FPackageName::IsValidLongPackageName(Path))
		{
			return false;
		}
		OutPackage = Path;
		OutName = FPackageName::GetLongPackageAssetName(Path);
		return true;
	}

	bool SavePackage(UPackage* Package, UObject* Asset)
	{
		const FString FileName = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Asset, *FileName, Args);
	}

	bool ReadFloatArray(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, TArray<float>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Obj->TryGetArrayField(Field, Values))
		{
			return false;
		}
		Out.Reset(Values->Num());
		for (const TSharedPtr<FJsonValue>& V : *Values)
		{
			Out.Add(static_cast<float>(V->AsNumber()));
		}
		return true;
	}

	/** Front face normal by the engine's convention for a triangle (P0, P1, P2). */
	FVector3f FaceNormal(const FVector3f& P0, const FVector3f& P1, const FVector3f& P2)
	{
		return FVector3f::CrossProduct(P2 - P0, P1 - P0);
	}
}

TArray<FDabdabaContentTableInfo> UDabdabaEditorLibrary::GetContentTableRegistrations()
{
	TArray<FDabdabaContentTableInfo> Out;
	for (const FDabdabaContentTableRegistration& Reg : GetDabdabaContentTableRegistrations())
	{
		FDabdabaContentTableInfo Info;
		Info.TableId = Reg.TableId;
		Info.FileName = Reg.FileName;
		if (Reg.GetRowStruct)
		{
			if (UScriptStruct* Struct = Reg.GetRowStruct())
			{
				Info.RowStructPath = Struct->GetPathName();
			}
		}
		Out.Add(MoveTemp(Info));
	}
	return Out;
}

bool UDabdabaEditorLibrary::ParseMeshJson(const FString& JsonText, TArray<FDabdabaMeshSection>& OutSections, FString& OutError)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("mesh JSON does not parse");
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Sections = nullptr;
	if (!Root->TryGetArrayField(TEXT("sections"), Sections))
	{
		OutError = TEXT("mesh JSON has no 'sections'");
		return false;
	}
	OutSections.Reset();
	for (const TSharedPtr<FJsonValue>& SectionValue : *Sections)
	{
		const TSharedPtr<FJsonObject> S = SectionValue->AsObject();
		if (!S.IsValid())
		{
			OutError = TEXT("section is not an object");
			return false;
		}
		FDabdabaMeshSection Section;
		Section.Material = S->GetStringField(TEXT("material"));
		TArray<float> P, N, UV, T;
		if (!DabdabaEditorLibrary::ReadFloatArray(S, TEXT("positions"), P) || !DabdabaEditorLibrary::ReadFloatArray(S, TEXT("normals"), N)
			|| !DabdabaEditorLibrary::ReadFloatArray(S, TEXT("uvs"), UV) || !DabdabaEditorLibrary::ReadFloatArray(S, TEXT("triangles"), T))
		{
			OutError = FString::Printf(TEXT("section '%s' misses positions, normals, uvs or triangles"), *Section.Material);
			return false;
		}
		const int32 NumVerts = P.Num() / 3;
		if (P.Num() % 3 != 0 || N.Num() != P.Num() || UV.Num() != NumVerts * 2 || T.Num() % 3 != 0)
		{
			OutError = FString::Printf(TEXT("section '%s' has inconsistent array lengths"), *Section.Material);
			return false;
		}
		for (int32 i = 0; i < NumVerts; ++i)
		{
			Section.Positions.Add(FVector3f(P[i * 3], P[i * 3 + 1], P[i * 3 + 2]));
			Section.Normals.Add(FVector3f(N[i * 3], N[i * 3 + 1], N[i * 3 + 2]));
			Section.UVs.Add(FVector2f(UV[i * 2], UV[i * 2 + 1]));
		}
		for (const float Index : T)
		{
			const int32 I = FMath::RoundToInt32(Index);
			if (I < 0 || I >= NumVerts)
			{
				OutError = FString::Printf(TEXT("section '%s' has triangle index %d out of range"), *Section.Material, I);
				return false;
			}
			Section.Triangles.Add(I);
		}
		OutSections.Add(MoveTemp(Section));
	}
	return true;
}

UStaticMesh* UDabdabaEditorLibrary::BuildStaticMeshFromJson(const FString& MeshJsonPath, const FString& AssetPath, const TMap<FString, FString>& MaterialPaths,
	const FString& FallbackMaterial, FString& OutError)
{
	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *MeshJsonPath))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *MeshJsonPath);
		return nullptr;
	}
	TArray<FDabdabaMeshSection> Sections;
	if (!ParseMeshJson(JsonText, Sections, OutError))
	{
		return nullptr;
	}
	if (Sections.Num() == 0)
	{
		OutError = TEXT("mesh has no sections");
		return nullptr;
	}

	FMeshDescription MeshDescription;
	FStaticMeshAttributes Attributes(MeshDescription);
	Attributes.Register();
	TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
	TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();

	TArray<FName> SlotOrder;
	for (const FDabdabaMeshSection& Section : Sections)
	{
		const FPolygonGroupID Group = MeshDescription.CreatePolygonGroup();
		const FName Slot(*Section.Material);
		SlotNames[Group] = Slot;
		SlotOrder.Add(Slot);

		TArray<FVertexInstanceID> Instances;
		Instances.Reserve(Section.Positions.Num());
		for (int32 i = 0; i < Section.Positions.Num(); ++i)
		{
			const FVertexID Vertex = MeshDescription.CreateVertex();
			Positions[Vertex] = Section.Positions[i];
			const FVertexInstanceID Instance = MeshDescription.CreateVertexInstance(Vertex);
			Normals[Instance] = Section.Normals[i].GetSafeNormal();
			UVs.Set(Instance, 0, Section.UVs[i]);
			Instances.Add(Instance);
		}
		for (int32 t = 0; t + 2 < Section.Triangles.Num(); t += 3)
		{
			int32 A = Section.Triangles[t], B = Section.Triangles[t + 1], C = Section.Triangles[t + 2];
			// The pipeline writes geometry in a right-handed frame and flips Y; orient each triangle to its vertex normals.
			const FVector3f Wanted = Section.Normals[A] + Section.Normals[B] + Section.Normals[C];
			if (FVector3f::DotProduct(DabdabaEditorLibrary::FaceNormal(Section.Positions[A], Section.Positions[B], Section.Positions[C]), Wanted) < 0.f)
			{
				Swap(B, C);
			}
			const FVertexInstanceID Tri[3] = {Instances[A], Instances[B], Instances[C]};
			MeshDescription.CreateTriangle(Group, Tri);
		}
	}

	FString PackageName, AssetName;
	if (!DabdabaEditorLibrary::SplitAssetPath(AssetPath, PackageName, AssetName))
	{
		OutError = FString::Printf(TEXT("invalid asset path %s"), *AssetPath);
		return nullptr;
	}
	UPackage* Package = CreatePackage(*PackageName);
	Package->FullyLoad();
	UStaticMesh* Mesh = FindObject<UStaticMesh>(Package, *AssetName);
	const bool bNew = Mesh == nullptr;
	if (bNew)
	{
		Mesh = NewObject<UStaticMesh>(Package, *AssetName, RF_Public | RF_Standalone);
	}
	Mesh->GetStaticMaterials().Reset();
	UMaterialInterface* Fallback = LoadObject<UMaterialInterface>(nullptr, *FallbackMaterial);
	for (const FName& Slot : SlotOrder)
	{
		const FString* MaterialPath = MaterialPaths.Find(Slot.ToString());
		UMaterialInterface* Material = MaterialPath ? LoadObject<UMaterialInterface>(nullptr, **MaterialPath) : nullptr;
		if (!Material)
		{
			if (MaterialPath)
			{
				UE_LOG(LogDabdabaEditor, Warning, TEXT("%s: material %s not found, using fallback"), *AssetName, **MaterialPath);
			}
			Material = Fallback;
		}
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, Slot, Slot));
	}

	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bBuildSimpleCollision = false;
	Params.bCommitMeshDescription = true;
	Params.bMarkPackageDirty = true;
	TArray<const FMeshDescription*> Descriptions = {&MeshDescription};
	if (!Mesh->BuildFromMeshDescriptions(Descriptions, Params))
	{
		OutError = TEXT("BuildFromMeshDescriptions failed");
		return nullptr;
	}
	if (Mesh->GetNumSourceModels() > 0)
	{
		// Keep the normals the pipeline wrote when PostEditChange rebuilds the mesh.
		Mesh->GetSourceModel(0).BuildSettings.bRecomputeNormals = false;
	}
	Mesh->CreateBodySetup();
	if (UBodySetup* Body = Mesh->GetBodySetup())
	{
		Body->CollisionTraceFlag = CTF_UseComplexAsSimple;
	}
	Mesh->PostEditChange();
	if (bNew)
	{
		FAssetRegistryModule::AssetCreated(Mesh);
	}
	if (!DabdabaEditorLibrary::SavePackage(Package, Mesh))
	{
		OutError = FString::Printf(TEXT("could not save %s"), *PackageName);
		return nullptr;
	}
	return Mesh;
}

bool UDabdabaEditorLibrary::ReadR16(const FString& Path, int32 Width, int32 Height, TArray<uint16>& OutHeights, FString& OutError)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	const int64 Expected = static_cast<int64>(Width) * Height * 2;
	if (Bytes.Num() != Expected)
	{
		OutError = FString::Printf(TEXT("%s: expected %lld bytes for %dx%d, found %d"), *Path, Expected, Width, Height, Bytes.Num());
		return false;
	}
	OutHeights.SetNumUninitialized(Width * Height);
	for (int32 i = 0; i < Width * Height; ++i)
	{
		OutHeights[i] = static_cast<uint16>(Bytes[i * 2] | (Bytes[i * 2 + 1] << 8));
	}
	return true;
}

ALandscape* UDabdabaEditorLibrary::ImportLandscapeFromTerrainJson(UWorld* World, const FString& TerrainJsonPath, const FString& MaterialPath, FString& OutError)
{
	if (!World)
	{
		OutError = TEXT("no world");
		return nullptr;
	}
	FString JsonText;
	TSharedPtr<FJsonObject> Meta;
	if (!FFileHelper::LoadFileToString(JsonText, *TerrainJsonPath) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonText), Meta) || !Meta.IsValid())
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *TerrainJsonPath);
		return nullptr;
	}
	const int32 Quads = static_cast<int32>(Meta->GetNumberField(TEXT("quads_per_component")));
	const TArray<TSharedPtr<FJsonValue>>& Scale = Meta->GetArrayField(TEXT("landscape_scale_cm"));
	const TSharedPtr<FJsonObject> Region = Meta->GetObjectField(TEXT("region_heightmap"));
	const int32 Width = static_cast<int32>(Region->GetNumberField(TEXT("width")));
	const int32 Height = static_cast<int32>(Region->GetNumberField(TEXT("height")));
	const TArray<TSharedPtr<FJsonValue>>& Location = Region->GetArrayField(TEXT("location_cm"));
	if (Scale.Num() != 3 || Location.Num() != 3 || Quads <= 0 || (Width - 1) % Quads != 0 || (Height - 1) % Quads != 0)
	{
		OutError = TEXT("terrain.json does not describe a whole number of landscape components");
		return nullptr;
	}

	TArray<uint16> Heights;
	const FString RawPath = FPaths::Combine(FPaths::GetPath(TerrainJsonPath), Region->GetStringField(TEXT("r16")));
	if (!ReadR16(RawPath, Width, Height, Heights, OutError))
	{
		return nullptr;
	}

	const FVector Origin(Location[0]->AsNumber(), Location[1]->AsNumber(), Location[2]->AsNumber());
	FActorSpawnParameters SpawnParams;
	SpawnParams.Name = MakeUniqueObjectName(World->PersistentLevel, ALandscape::StaticClass(), TEXT("DabdabaLandscape"));
	ALandscape* Landscape = World->SpawnActor<ALandscape>(ALandscape::StaticClass(), Origin, FRotator::ZeroRotator, SpawnParams);
	if (!Landscape)
	{
		OutError = TEXT("could not spawn the landscape actor");
		return nullptr;
	}
	Landscape->SetActorRelativeScale3D(FVector(Scale[0]->AsNumber() / 100.0, Scale[1]->AsNumber() / 100.0, Scale[2]->AsNumber() / 100.0));
	if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, *MaterialPath))
	{
		Landscape->LandscapeMaterial = Material;
	}
	else
	{
		UE_LOG(LogDabdabaEditor, Warning, TEXT("Landscape material %s not found; the default material is used"), *MaterialPath);
	}

	TMap<FGuid, TArray<uint16>> HeightData;
	HeightData.Add(FGuid(), MoveTemp(Heights));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> LayerData;
	LayerData.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());
	// One section per component, Quads quads per section: every 256 m tile is exactly one component.
	Landscape->Import(FGuid::NewGuid(), 0, 0, Width - 1, Height - 1, 1, Quads, HeightData, nullptr, LayerData, ELandscapeImportAlphamapType::Additive);
	Landscape->SetActorLabel(TEXT("DabdabaLandscape"));

	if (ULandscapeInfo* Info = Landscape->GetLandscapeInfo())
	{
		Info->UpdateLayerInfoMap(Landscape);
		if (World->GetWorldPartition())
		{
			if (ULandscapeSubsystem* Landscapes = World->GetSubsystem<ULandscapeSubsystem>())
			{
				// One streaming proxy per component, so each tile streams on its own.
				Landscapes->ChangeGridSize(Info, 1);
			}
		}
	}
	return Landscape;
}

AActor* UDabdabaEditorLibrary::SpawnInstancedMeshActor(UWorld* World, const FString& ActorLabel, const FString& MeshPath, const TArray<FTransform>& Transforms,
	const FName FolderPath, FString& OutError)
{
	if (!World)
	{
		OutError = TEXT("no world");
		return nullptr;
	}
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *MeshPath);
	if (!Mesh)
	{
		OutError = FString::Printf(TEXT("mesh %s not found"), *MeshPath);
		return nullptr;
	}
	if (Transforms.Num() == 0)
	{
		OutError = TEXT("no instances");
		return nullptr;
	}
	// Centre the actor on its instances so World Partition puts it in the right cell.
	FVector Centre = FVector::ZeroVector;
	for (const FTransform& T : Transforms)
	{
		Centre += T.GetLocation();
	}
	Centre /= Transforms.Num();

	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform(Centre));
	if (!Actor)
	{
		OutError = TEXT("could not spawn actor");
		return nullptr;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	Actor->SetRootComponent(Root);
	Actor->AddInstanceComponent(Root);
	Root->RegisterComponent();
	Root->SetWorldLocation(Centre);

	UHierarchicalInstancedStaticMeshComponent* Instances = NewObject<UHierarchicalInstancedStaticMeshComponent>(Actor, TEXT("Instances"));
	Instances->SetMobility(EComponentMobility::Static);
	Instances->SetStaticMesh(Mesh);
	Instances->SetupAttachment(Root);
	Actor->AddInstanceComponent(Instances);
	Instances->RegisterComponent();
	Instances->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);

	Actor->SetActorLabel(ActorLabel);
	if (!FolderPath.IsNone())
	{
		Actor->SetFolderPath(FolderPath);
	}
	return Actor;
}


AVolume* UDabdabaEditorLibrary::SpawnPrismVolume(UWorld* World, TSubclassOf<AVolume> VolumeClass, const TArray<FVector2D>& Polygon, const TArray<int32>& Triangles,
	float ZMin, float ZMax, const FString& ActorLabel, FString& OutError)
{
	if (!World || !*VolumeClass)
	{
		OutError = TEXT("no world or volume class");
		return nullptr;
	}
	if (Polygon.Num() < 3 || Triangles.Num() < 3 || ZMax <= ZMin)
	{
		OutError = TEXT("prism needs at least three points, one triangle and ZMax > ZMin");
		return nullptr;
	}
	FVector2D Centre = FVector2D::ZeroVector;
	for (const FVector2D& P : Polygon)
	{
		Centre += P;
	}
	Centre /= Polygon.Num();

	UDabdabaPrismBrushBuilder* Builder = NewObject<UDabdabaPrismBrushBuilder>();
	for (const FVector2D& P : Polygon)
	{
		Builder->Polygon.Add(P - Centre);
	}
	Builder->Triangles = Triangles;
	Builder->ZMin = 0.f;
	Builder->ZMax = ZMax - ZMin;

	AVolume* Volume = World->SpawnActor<AVolume>(VolumeClass, FTransform(FVector(Centre.X, Centre.Y, ZMin)));
	if (!Volume)
	{
		OutError = TEXT("could not spawn the volume");
		return nullptr;
	}
	UActorFactory::CreateBrushForVolumeActor(Volume, Builder);
	Volume->SetActorLabel(ActorLabel);
	Volume->PostEditChange();
	return Volume;
}

bool UDabdabaEditorLibrary::ImportStringTableCsv(const FString& AssetPath, const FString& CsvPath, FString& OutError)
{
	FString PackageName, AssetName;
	if (!DabdabaEditorLibrary::SplitAssetPath(AssetPath, PackageName, AssetName))
	{
		OutError = FString::Printf(TEXT("invalid asset path %s"), *AssetPath);
		return false;
	}
	UPackage* Package = CreatePackage(*PackageName);
	Package->FullyLoad();
	UStringTable* Table = FindObject<UStringTable>(Package, *AssetName);
	const bool bNew = Table == nullptr;
	if (bNew)
	{
		Table = NewObject<UStringTable>(Package, *AssetName, RF_Public | RF_Standalone);
	}
	if (!Table->GetMutableStringTable()->ImportStrings(CsvPath))
	{
		OutError = FString::Printf(TEXT("could not import %s"), *CsvPath);
		return false;
	}
	if (bNew)
	{
		FAssetRegistryModule::AssetCreated(Table);
	}
	Package->MarkPackageDirty();
	if (!DabdabaEditorLibrary::SavePackage(Package, Table))
	{
		OutError = FString::Printf(TEXT("could not save %s"), *PackageName);
		return false;
	}
	return true;
}

FString UDabdabaEditorLibrary::GetPipelineExportDir(const FString& RegionId)
{
	// Game/ is the project folder; the repository root is one level up.
	const FString RepoRoot = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("..")));
	return FPaths::Combine(RepoRoot, TEXT("Tools"), TEXT("MapPipeline"), TEXT("build"), RegionId, TEXT("export"));
}
