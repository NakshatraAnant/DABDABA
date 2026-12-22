// Copyright DABDABA. All rights reserved.

#include "Animation/DabdabaActionAnimComponent.h"
#include "Animation/DabdabaAnimTypes.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rules/AnimRules.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DabdabaAnimTests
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
			Table->ForeachRow<T>(TEXT("DabdabaAnimTests"), [&Rows](const FName&, const T& Row) { Rows.Add(Row); });
		}
		return Rows;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaAnimTablesTest, "Dabdaba.Anim.Tables", DabdabaAnimTests::Flags)
bool FDabdabaAnimTablesTest::RunTest(const FString&)
{
	const TArray<FDabdabaAnimRow> Clips = DabdabaAnimTests::LoadRows<FDabdabaAnimRow>(*this, TEXT("Animations.json"));
	TestTrue(TEXT("The catalogue has its clips"), Clips.Num() >= 150);
	int32 Requestable = 0;
	for (const FDabdabaAnimRow& Row : Clips)
	{
		TestTrue(FString::Printf(TEXT("%s has a name"), *Row.Id), !Row.DisplayName.IsEmpty());
		TestEqual(FString::Printf(TEXT("%s: procedural layers have no asset"), *Row.Id), Row.Kind == TEXT("procedural"), Row.Asset.IsEmpty());
		if (Row.bPlayerCanRequest)
		{
			++Requestable;
			TestTrue(FString::Printf(TEXT("%s: player clips are playable kinds"), *Row.Id), UDabdabaActionAnimComponent::IsPlayableKind(Row.Kind));
			TestEqual(FString::Printf(TEXT("%s: player clips never fight"), *Row.Id), Row.Violence, FString(TEXT("none")));
		}
		if (UDabdabaActionAnimComponent::IsPlayableKind(Row.Kind))
		{
			TestFalse(FString::Printf(TEXT("%s has a montage slot"), *Row.Id), UDabdabaActionAnimComponent::SlotNameFor(Row.Slot).IsNone());
		}
	}
	TestTrue(TEXT("The action wheel has clips"), Requestable >= 10);

	const TArray<FDabdabaAnimSettingsRow> Settings = DabdabaAnimTests::LoadRows<FDabdabaAnimSettingsRow>(*this, TEXT("AnimSettings.json"));
	if (TestEqual(TEXT("One settings row"), Settings.Num(), 1))
	{
		const dabdaba::rules::anim::FGaitSpeeds G = DabdabaAnim::GaitSpeeds(Settings[0]);
		TestTrue(TEXT("Gait speeds rise"), G.WalkFrom < G.JogFrom && G.JogFrom < G.RunFrom && G.RunFrom < G.SprintFrom);
		TestEqual(TEXT("Head bone"), Settings[0].BoneHead, FString(TEXT("head")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaAnimActionsTest, "Dabdaba.Anim.Actions", DabdabaAnimTests::Flags)
bool FDabdabaAnimActionsTest::RunTest(const FString&)
{
	using namespace dabdaba::rules::anim;
	TestEqual(TEXT("FullBody slot"), UDabdabaActionAnimComponent::SlotNameFor(TEXT("FullBody")), FName(TEXT("FullBody")));
	TestTrue(TEXT("Layer clips do not play as actions"), UDabdabaActionAnimComponent::SlotNameFor(TEXT("Layer")).IsNone());
	TestFalse(TEXT("A pose database is not an action"), UDabdabaActionAnimComponent::IsPlayableKind(TEXT("database")));
	TestEqual(TEXT("Busy key"), UDabdabaActionAnimComponent::ReasonKey(EActionAnimError::Busy), FName(TEXT("Action.Error.Busy")));
	TestTrue(TEXT("Ok has no key"), UDabdabaActionAnimComponent::ReasonKey(EActionAnimError::Ok).IsNone());

	const TArray<FDabdabaAnimRow> Clips = DabdabaAnimTests::LoadRows<FDabdabaAnimRow>(*this, TEXT("Animations.json"));
	std::vector<FAnimDef> Defs;
	for (const FDabdabaAnimRow& Row : Clips)
	{
		Defs.push_back(DabdabaAnim::ToDef(Row));
	}
	FActionContext Player;
	TestTrue(TEXT("A player can sit on a bench"), CanStartAction("soc_sit_bench", Defs, Player) == EActionAnimError::Ok);
	TestTrue(TEXT("A player cannot start a cuffing clip"), CanStartAction("job_police_cuff", Defs, Player) == EActionAnimError::NotRequestable);
	FActionContext Server;
	Server.bFromServerEvent = true;
	TestTrue(TEXT("The arrest system can"), CanStartAction("job_police_cuff", Defs, Server) == EActionAnimError::Ok);
	TestTrue(TEXT("Asset path gets its object name"), DabdabaAnim::AssetPath(TEXT("/Game/Characters/Animations/Social/AM_SitBench")).ToString().EndsWith(TEXT("AM_SitBench.AM_SitBench")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaAnimRulesTest, "Dabdaba.Anim.Rules", DabdabaAnimTests::Flags)
bool FDabdabaAnimRulesTest::RunTest(const FString&)
{
	using namespace dabdaba::rules::anim;
	// The same maths the wasm tests cover, run once inside the engine build to catch compiler differences.
	const FTwoBoneResult R = SolveTwoBoneIK({0, 0, 100}, {0, 0, 55}, {0, 0, 10}, {10, 0, 25}, {100, 0, 55});
	TestTrue(TEXT("IK reaches"), R.bReached);
	TestEqual(TEXT("IK keeps the thigh length"), Length(Sub(R.Mid, FV3{0, 0, 100})), 45.0, 1e-6);
	TestTrue(TEXT("Gait"), PickGait(700.0, EGait::Idle, 1.0) == EGait::Sprint);
	FAnimLodInput Far;
	Far.DistanceM = 200.0;
	TestEqual(TEXT("Far characters update rarely"), AnimLodFor(Far).UpdateEvery, 8);
	return true;
}

#endif
