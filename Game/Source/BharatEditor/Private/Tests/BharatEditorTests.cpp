// Copyright [Working title]. All rights reserved.

#include "Algo/Reverse.h"
#include "BharatEditorLibrary.h"
#include "BharatEditorModule.h"
#include "BharatImportMapCommandlet.h"
#include "BharatPrismBrushBuilder.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatEditorParseMeshTest, "Bharat.Editor.ParseMeshJson",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBharatEditorParseMeshTest::RunTest(const FString& Parameters)
{
	const FString Good = TEXT(R"({"units":"cm","sections":[{"material":"road_asphalt",
		"positions":[0,0,0, 100,0,0, 0,100,0],"normals":[0,0,1, 0,0,1, 0,0,1],"uvs":[0,0, 1,0, 0,1],"triangles":[0,1,2]}]})");
	TArray<FBharatMeshSection> Sections;
	FString Error;
	TestTrue(TEXT("valid mesh parses"), UBharatEditorLibrary::ParseMeshJson(Good, Sections, Error));
	if (TestEqual(TEXT("one section"), Sections.Num(), 1))
	{
		TestEqual(TEXT("material"), Sections[0].Material, FString(TEXT("road_asphalt")));
		TestEqual(TEXT("three vertices"), Sections[0].Positions.Num(), 3);
		TestEqual(TEXT("one triangle"), Sections[0].Triangles.Num(), 3);
		TestEqual(TEXT("uv"), Sections[0].UVs[1], FVector2f(1.f, 0.f));
	}

	const FString BadIndex = TEXT(R"({"sections":[{"material":"x","positions":[0,0,0, 1,0,0, 0,1,0],"normals":[0,0,1, 0,0,1, 0,0,1],"uvs":[0,0, 1,0, 0,1],"triangles":[0,1,3]}]})");
	TestFalse(TEXT("out-of-range index is rejected"), UBharatEditorLibrary::ParseMeshJson(BadIndex, Sections, Error));
	const FString BadLengths = TEXT(R"({"sections":[{"material":"x","positions":[0,0,0, 1,0,0],"normals":[0,0,1],"uvs":[0,0, 1,0],"triangles":[]}]})");
	TestFalse(TEXT("mismatched normals are rejected"), UBharatEditorLibrary::ParseMeshJson(BadLengths, Sections, Error));
	TestFalse(TEXT("non-JSON is rejected"), UBharatEditorLibrary::ParseMeshJson(TEXT("not json"), Sections, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatEditorReadR16Test, "Bharat.Editor.ReadR16",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBharatEditorReadR16Test::RunTest(const FString& Parameters)
{
	const FString Path = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("BharatEditorTests"), TEXT("test.r16"));
	// 2 x 2 heights: 0, 1, 32768, 65535, little-endian.
	const TArray<uint8> Bytes = {0x00, 0x00, 0x01, 0x00, 0x00, 0x80, 0xFF, 0xFF};
	TestTrue(TEXT("fixture written"), FFileHelper::SaveArrayToFile(Bytes, *Path));
	TArray<uint16> Heights;
	FString Error;
	if (TestTrue(TEXT("reads 2x2"), UBharatEditorLibrary::ReadR16(Path, 2, 2, Heights, Error)))
	{
		TestEqual(TEXT("h0"), Heights[0], static_cast<uint16>(0));
		TestEqual(TEXT("h1"), Heights[1], static_cast<uint16>(1));
		TestEqual(TEXT("h2 sea level"), Heights[2], static_cast<uint16>(32768));
		TestEqual(TEXT("h3"), Heights[3], static_cast<uint16>(65535));
	}
	TestFalse(TEXT("wrong size is rejected"), UBharatEditorLibrary::ReadR16(Path, 3, 3, Heights, Error));
	IFileManager::Get().Delete(*Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatEditorImportStepsTest, "Bharat.Editor.ImportSteps",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBharatEditorImportStepsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("maps"), UBharatImportMapCommandlet::ScriptForStep(TEXT("maps")), FString(TEXT("bharat_create_maps.py")));
	TestEqual(TEXT("data"), UBharatImportMapCommandlet::ScriptForStep(TEXT("data")), FString(TEXT("bharat_import_data.py")));
	TestTrue(TEXT("unknown step"), UBharatImportMapCommandlet::ScriptForStep(TEXT("bogus")).IsEmpty());
	for (const FString& Script : FBharatEditorModule::GetImportSteps())
	{
		const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Python"), Script);
		TestTrue(FString::Printf(TEXT("%s exists"), *Script), FPaths::FileExists(Path));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatEditorContentTablesTest, "Bharat.Editor.ContentTables",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBharatEditorContentTablesTest::RunTest(const FString& Parameters)
{
	const TArray<FBharatContentTableInfo> Tables = UBharatEditorLibrary::GetContentTableRegistrations();
	TestTrue(TEXT("tables are registered"), Tables.Num() > 0);
	for (const FBharatContentTableInfo& Info : Tables)
	{
		TestFalse(FString::Printf(TEXT("%s has a file"), *Info.TableId), Info.FileName.IsEmpty());
		TestTrue(FString::Printf(TEXT("%s has a /Script row struct"), *Info.TableId), Info.RowStructPath.StartsWith(TEXT("/Script/")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatEditorPrismAreaTest, "Bharat.Editor.PrismOrientation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBharatEditorPrismAreaTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Ccw = {FVector2D(0, 0), FVector2D(100, 0), FVector2D(100, 100), FVector2D(0, 100)};
	TArray<FVector2D> Cw = Ccw;
	Algo::Reverse(Cw);
	TestEqual(TEXT("ccw area"), UBharatPrismBrushBuilder::SignedArea2(Ccw), 20000.0);
	TestEqual(TEXT("cw area"), UBharatPrismBrushBuilder::SignedArea2(Cw), -20000.0);
	return true;
}

#endif
