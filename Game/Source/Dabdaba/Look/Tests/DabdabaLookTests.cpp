// Copyright DABDABA. All rights reserved.

#include "Core/DabdabaContentSubsystem.h"
#include "GameFramework/Actor.h"
#include "Look/DabdabaFarCrowd.h"
#include "Look/DabdabaLookCapture.h"
#include "Look/DabdabaLookEffects.h"
#include "Look/DabdabaLookSubsystem.h"
#include "Look/DabdabaLookTypes.h"
#include "Look/DabdabaSharedAnimation.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DabdabaLookTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	template <typename T>
	TArray<T> LoadRows(FAutomationTestBase& Test, const TCHAR* File)
	{
		TArray<T> Rows;
		FString Text;
		if (!Test.TestTrue(FString::Printf(TEXT("Read %s"), File), FFileHelper::LoadFileToString(Text, *FPaths::Combine(UDabdabaContentSubsystem::GetGeneratedContentDir(), File))))
		{
			return Rows;
		}
		TArray<FString> Problems;
		const UDataTable* Table = UDabdabaContentSubsystem::BuildTableFromJson(GetTransientPackage(), T::StaticStruct(), Text, FName(File), Problems);
		for (const FString& Problem : Problems)
		{
			Test.AddError(FString::Printf(TEXT("%s: %s"), File, *Problem));
		}
		if (Table)
		{
			Table->ForeachRow<T>(TEXT("DabdabaLookTests"), [&Rows](const FName&, const T& Row) { Rows.Add(Row); });
		}
		return Rows;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaLookTablesTest, "Dabdaba.Look.Tables", DabdabaLookTests::Flags)
bool FDabdabaLookTablesTest::RunTest(const FString&)
{
	TestEqual(TEXT("a row for each preset"), DabdabaLookTests::LoadRows<FDabdabaLookPresetRow>(*this, TEXT("LookPresets.json")).Num(), static_cast<int32>(dabdaba::rules::LookPresetCount));
	TestEqual(TEXT("a row for each chapter"), DabdabaLookTests::LoadRows<FDabdabaLookEraRow>(*this, TEXT("LookEras.json")).Num(), 13);
	TestEqual(TEXT("twelve photo-match shots"), DabdabaLookTests::LoadRows<FDabdabaLookBookmarkRow>(*this, TEXT("LookBookmarks.json")).Num(), 12);
	TestEqual(TEXT("one camera"), DabdabaLookTests::LoadRows<FDabdabaLookCameraRow>(*this, TEXT("LookCamera.json")).Num(), 1);
	TestTrue(TEXT("switches"), DabdabaLookTests::LoadRows<FDabdabaLookFeatureRow>(*this, TEXT("LookFeatures.json")).Num() > 0);
	TestTrue(TEXT("skin"), DabdabaLookTests::LoadRows<FDabdabaLookSkinRow>(*this, TEXT("LookSkin.json")).Num() > 0);
	TestTrue(TEXT("vehicle dress"), DabdabaLookTests::LoadRows<FDabdabaLookVehicleDressRow>(*this, TEXT("LookVehicleDress.json")).Num() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaLookBlendTest, "Dabdaba.Look.Blend", DabdabaLookTests::Flags)
bool FDabdabaLookBlendTest::RunTest(const FString&)
{
	const TArray<FDabdabaLookPresetRow> Rows = DabdabaLookTests::LoadRows<FDabdabaLookPresetRow>(*this, TEXT("LookPresets.json"));
	TArray<const FDabdabaLookPresetRow*> Presets;
	for (const FDabdabaLookPresetRow& Row : Rows)
	{
		Presets.Add(&Row);
	}
	dabdaba::rules::FLookMoment Noon;
	Noon.SunElevationDeg = 70.0;
	dabdaba::rules::FLookMoment Night;
	Night.SunElevationDeg = -40.0;
	const FDabdabaLookGrade Day = UDabdabaLookSubsystem::Blend(Presets, dabdaba::rules::LookWeights(Noon));
	const FDabdabaLookGrade Dark = UDabdabaLookSubsystem::Blend(Presets, dabdaba::rules::LookWeights(Night));
	TestTrue(TEXT("the sun is strong at noon and gone at night"), Day.SunScale > 1.f && Dark.SunScale < 0.1f);
	TestTrue(TEXT("night is exposed for longer"), Dark.ExposureBias > Day.ExposureBias + 2.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaLookCaptureTest, "Dabdaba.Look.Capture", DabdabaLookTests::Flags)
bool FDabdabaLookCaptureTest::RunTest(const FString&)
{
	const TArray<FDabdabaLookPresetRow> PresetRows = DabdabaLookTests::LoadRows<FDabdabaLookPresetRow>(*this, TEXT("LookPresets.json"));
	const TArray<FDabdabaLookBookmarkRow> BookmarkRows = DabdabaLookTests::LoadRows<FDabdabaLookBookmarkRow>(*this, TEXT("LookBookmarks.json"));
	TArray<const FDabdabaLookPresetRow*> Presets;
	TArray<const FDabdabaLookBookmarkRow*> Bookmarks;
	for (const FDabdabaLookPresetRow& Row : PresetRows) { Presets.Add(&Row); }
	for (const FDabdabaLookBookmarkRow& Row : BookmarkRows) { Bookmarks.Add(&Row); }
	TestEqual(TEXT("one picture a shot"), UDabdabaLookCaptureSubsystem::PlanShots(Bookmarks, Presets, {}, false).Num(), 12);
	TestEqual(TEXT("and one for each preset"), UDabdabaLookCaptureSubsystem::PlanShots(Bookmarks, Presets, {}, true).Num(), 12 * 8);
	const TArray<FDabdabaLookShot> One = UDabdabaLookCaptureSubsystem::PlanShots(Bookmarks, Presets, {TEXT("docks_dawn")}, false);
	TestTrue(TEXT("only the shot asked for"), One.Num() == 1 && One[0].CameraTag == TEXT("LookShot.docks_dawn"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaLookEraTest, "Dabdaba.Look.Era", DabdabaLookTests::Flags)
bool FDabdabaLookEraTest::RunTest(const FString&)
{
	FDabdabaLookEraRow Era;
	Era.MaterialSwaps = {TEXT("ground=wet_macadam"), TEXT("wall=lime_plaster")};
	TestEqual(TEXT("swap found"), Era.FindSurface(TEXT("wall")), FString(TEXT("lime_plaster")));
	TestTrue(TEXT("no swap"), Era.FindSurface(TEXT("roof")).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaLookSwitchesTest, "Dabdaba.Look.Switches", DabdabaLookTests::Flags)
bool FDabdabaLookSwitchesTest::RunTest(const FString&)
{
	FDabdabaLookFeatureRow Row;
	Row.Standard = 1.f;
	Row.High = 2.f;
	Row.Ultra = 3.f;
	TestEqual(TEXT("Standard"), UDabdabaLookSubsystem::FeatureFor(Row, 0), 1.f);
	TestEqual(TEXT("High"), UDabdabaLookSubsystem::FeatureFor(Row, 1), 2.f);
	TestEqual(TEXT("Ultra"), UDabdabaLookSubsystem::FeatureFor(Row, 2), 3.f);

	AActor* Actor = NewObject<AActor>();
	TestEqual(TEXT("not clutter"), UDabdabaLookSubsystem::ClutterLevel(*Actor), 0);
	Actor->Tags.Add(TEXT("Clutter.2"));
	TestEqual(TEXT("second layer"), UDabdabaLookSubsystem::ClutterLevel(*Actor), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaLookCrowdTest, "Dabdaba.Look.Crowd", DabdabaLookTests::Flags)
bool FDabdabaLookCrowdTest::RunTest(const FString&)
{
	bool bForward = false;
	TestEqual(TEXT("walks out"), UDabdabaFarCrowdSubsystem::WalkTo(100.f, 100.f, 5.0, 1000.f, bForward), 600.f, 0.1f);
	TestTrue(TEXT("facing forward"), bForward);
	TestEqual(TEXT("and back"), UDabdabaFarCrowdSubsystem::WalkTo(100.f, 100.f, 12.0, 1000.f, bForward), 700.f, 0.1f);
	TestFalse(TEXT("facing back"), bForward);
	TestTrue(TEXT("stands"), UDabdabaSharedPoseProcessor::PoseFor(0.f) == EDabdabaSharedPose::Idle);
	TestTrue(TEXT("walks"), UDabdabaSharedPoseProcessor::PoseFor(130.f) == EDabdabaSharedPose::Walk);
	TestTrue(TEXT("hurries"), UDabdabaSharedPoseProcessor::PoseFor(300.f) == EDabdabaSharedPose::Hurry);
	const FVector Post(1234.0, 5678.0, 0.0);
	TestTrue(TEXT("a lamp keeps its colour"), ADabdabaLookEffects::LampColour(Post) == ADabdabaLookEffects::LampColour(Post));
	return true;
}

#endif
