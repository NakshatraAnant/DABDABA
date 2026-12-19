// Copyright DABDABA. All rights reserved.

#include "Algo/Reverse.h"
#include "DabdabaEditorLibrary.h"
#include "DabdabaEditorModule.h"
#include "DabdabaImportMapCommandlet.h"
#include "DabdabaPrismBrushBuilder.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaEditorParseMeshTest, "Dabdaba.Editor.ParseMeshJson",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDabdabaEditorParseMeshTest::RunTest(const FString& Parameters)
{
	const FString Good = TEXT(R"({"units":"cm","sections":[{"material":"road_asphalt",
		"positions":[0,0,0, 100,0,0, 0,100,0],"normals":[0,0,1, 0,0,1, 0,0,1],"uvs":[0,0, 1,0, 0,1],"triangles":[0,1,2]}]})");
	TArray<FDabdabaMeshSection> Sections;
	FString Error;
	TestTrue(TEXT("valid mesh parses"), UDabdabaEditorLibrary::ParseMeshJson(Good, Sections, Error));
	if (TestEqual(TEXT("one section"), Sections.Num(), 1))
	{
		TestEqual(TEXT("material"), Sections[0].Material, FString(TEXT("road_asphalt")));
		TestEqual(TEXT("three vertices"), Sections[0].Positions.Num(), 3);
		TestEqual(TEXT("one triangle"), Sections[0].Triangles.Num(), 3);
		TestEqual(TEXT("uv"), Sections[0].UVs[1], FVector2f(1.f, 0.f));
	}

	const FString BadIndex = TEXT(R"({"sections":[{"material":"x","positions":[0,0,0, 1,0,0, 0,1,0],"normals":[0,0,1, 0,0,1, 0,0,1],"uvs":[0,0, 1,0, 0,1],"triangles":[0,1,3]}]})");
	TestFalse(TEXT("out-of-range index is rejected"), UDabdabaEditorLibrary::ParseMeshJson(BadIndex, Sections, Error));
	const FString BadLengths = TEXT(R"({"sections":[{"material":"x","positions":[0,0,0, 1,0,0],"normals":[0,0,1],"uvs":[0,0, 1,0],"triangles":[]}]})");
	TestFalse(TEXT("mismatched normals are rejected"), UDabdabaEditorLibrary::ParseMeshJson(BadLengths, Sections, Error));
	TestFalse(TEXT("non-JSON is rejected"), UDabdabaEditorLibrary::ParseMeshJson(TEXT("not json"), Sections, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaEditorReadR16Test, "Dabdaba.Editor.ReadR16",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDabdabaEditorReadR16Test::RunTest(const FString& Parameters)
{
	const FString Path = FPaths::Combine(FPaths::ProjectIntermediateDir(), TEXT("DabdabaEditorTests"), TEXT("test.r16"));
	// 2 x 2 heights: 0, 1, 32768, 65535, little-endian.
	const TArray<uint8> Bytes = {0x00, 0x00, 0x01, 0x00, 0x00, 0x80, 0xFF, 0xFF};
	TestTrue(TEXT("fixture written"), FFileHelper::SaveArrayToFile(Bytes, *Path));
	TArray<uint16> Heights;
	FString Error;
	if (TestTrue(TEXT("reads 2x2"), UDabdabaEditorLibrary::ReadR16(Path, 2, 2, Heights, Error)))
	{
		TestEqual(TEXT("h0"), Heights[0], static_cast<uint16>(0));
		TestEqual(TEXT("h1"), Heights[1], static_cast<uint16>(1));
		TestEqual(TEXT("h2 sea level"), Heights[2], static_cast<uint16>(32768));
		TestEqual(TEXT("h3"), Heights[3], static_cast<uint16>(65535));
	}
	TestFalse(TEXT("wrong size is rejected"), UDabdabaEditorLibrary::ReadR16(Path, 3, 3, Heights, Error));
	IFileManager::Get().Delete(*Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaEditorImportStepsTest, "Dabdaba.Editor.ImportSteps",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDabdabaEditorImportStepsTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("maps"), UDabdabaImportMapCommandlet::ScriptForStep(TEXT("maps")), FString(TEXT("dabdaba_create_maps.py")));
	TestEqual(TEXT("data"), UDabdabaImportMapCommandlet::ScriptForStep(TEXT("data")), FString(TEXT("dabdaba_import_data.py")));
	TestTrue(TEXT("unknown step"), UDabdabaImportMapCommandlet::ScriptForStep(TEXT("bogus")).IsEmpty());
	for (const FString& Script : FDabdabaEditorModule::GetImportSteps())
	{
		const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Python"), Script);
		TestTrue(FString::Printf(TEXT("%s exists"), *Script), FPaths::FileExists(Path));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaEditorContentTablesTest, "Dabdaba.Editor.ContentTables",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDabdabaEditorContentTablesTest::RunTest(const FString& Parameters)
{
	const TArray<FDabdabaContentTableInfo> Tables = UDabdabaEditorLibrary::GetContentTableRegistrations();
	TestTrue(TEXT("tables are registered"), Tables.Num() > 0);
	for (const FDabdabaContentTableInfo& Info : Tables)
	{
		TestFalse(FString::Printf(TEXT("%s has a file"), *Info.TableId), Info.FileName.IsEmpty());
		TestTrue(FString::Printf(TEXT("%s has a /Script row struct"), *Info.TableId), Info.RowStructPath.StartsWith(TEXT("/Script/")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaEditorPrismAreaTest, "Dabdaba.Editor.PrismOrientation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDabdabaEditorPrismAreaTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Ccw = {FVector2D(0, 0), FVector2D(100, 0), FVector2D(100, 100), FVector2D(0, 100)};
	TArray<FVector2D> Cw = Ccw;
	Algo::Reverse(Cw);
	TestEqual(TEXT("ccw area"), UDabdabaPrismBrushBuilder::SignedArea2(Ccw), 20000.0);
	TestEqual(TEXT("cw area"), UDabdabaPrismBrushBuilder::SignedArea2(Cw), -20000.0);
	return true;
}

#endif
