// Copyright DABDABA. All rights reserved.

#include "Character/DabdabaAppearance.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/DataTable.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Net/DabdabaPlayerState.h"
#include "Rules/CampaignRules.h"
#include "Rules/DialogueRules.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Story/DabdabaStoryDirector.h"
#include "Story/DabdabaStoryTypes.h"
#include "UI/Apps/DabdabaBahiApp.h"
#include "UI/DabdabaText.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DabdabaStoryTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter;

	template <typename T>
	TArray<T> LoadRows(FAutomationTestBase& Test, const TCHAR* File)
	{
		TArray<T> Rows;
		FString Text;
		const FString Path = FPaths::Combine(UDabdabaContentSubsystem::GetGeneratedContentDir(), File);
		if (!Test.TestTrue(FString::Printf(TEXT("Read %s"), File), FFileHelper::LoadFileToString(Text, *Path)))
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
			Table->ForeachRow<T>(TEXT("DabdabaStoryTests"), [&Rows](const FName&, const T& Row) { Rows.Add(Row); });
		}
		return Rows;
	}

	TSharedPtr<FJsonObject> Parse(const TCHAR* Text)
	{
		TSharedPtr<FJsonObject> Out;
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Out);
		return Out;
	}

	bool HasBoth(const FString& Key)
	{
		return DabdabaText::Has(Key + TEXT(".M")) && DabdabaText::Has(Key + TEXT(".F"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaStoryGraphTest, "Dabdaba.Story.CampaignCanBeFinished", DabdabaStoryTests::Flags)
bool FDabdabaStoryGraphTest::RunTest(const FString&)
{
	std::vector<dabdaba::rules::story::FStoryMission> Rules;
	for (const FDabdabaStoryMissionRow& Row : DabdabaStoryTests::LoadRows<FDabdabaStoryMissionRow>(*this, TEXT("Campaign.json")))
	{
		UDabdabaStoryMissionDefinition* Mission = NewObject<UDabdabaStoryMissionDefinition>();
		TArray<FString> Problems;
		Mission->InitFromRow(Row, Problems);
		for (const FString& Problem : Problems)
		{
			AddError(Problem);
		}
		TestTrue(*(Mission->TitleKey() + TEXT(" has a title")), DabdabaText::Has(Mission->TitleKey()));
		for (const FDabdabaStoryObjective& Objective : Mission->Objectives)
		{
			TestTrue(*(Objective.TitleKey() + TEXT(" has words")), DabdabaText::Has(Objective.TitleKey()));
			TestTrue(*(Objective.TitleKey() + TEXT(" can be run")), !Mission->bPlayable || UDabdabaStoryMissionDefinition::IsKindSupported(Objective.Kind));
		}
		Rules.push_back(Mission->ToRules());
	}
	TestTrue(TEXT("The campaign is there"), Rules.size() > 20);
	for (const std::string& Problem : dabdaba::rules::story::ValidateGraph(Rules))
	{
		AddError(UTF8_TO_TCHAR(Problem.c_str()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaStoryWordsTest, "Dabdaba.Story.EveryLineHasBothGrammars", DabdabaStoryTests::Flags)
bool FDabdabaStoryWordsTest::RunTest(const FString&)
{
	const TArray<FDabdabaStoryLineRow> Lines = DabdabaStoryTests::LoadRows<FDabdabaStoryLineRow>(*this, TEXT("CampaignLines.json"));
	TestTrue(TEXT("Lines loaded"), Lines.Num() > 0);
	for (const FDabdabaStoryLineRow& Line : Lines)
	{
		TestTrue(*Line.Id, DabdabaStoryTests::HasBoth(TEXT("Line.") + Line.Id));
		TestTrue(*(Line.Id + TEXT(" speaker")), DabdabaText::Has(TEXT("Speaker.") + Line.Speaker));
	}
	for (const FDabdabaBahiPageRow& Page : DabdabaStoryTests::LoadRows<FDabdabaBahiPageRow>(*this, TEXT("BahiPages.json")))
	{
		TestFalse(*(Page.Id + TEXT(" has its own writing")), Page.Original.IsEmpty());
		TestTrue(*Page.Id, DabdabaStoryTests::HasBoth(TEXT("Bahi.") + Page.Id) && DabdabaText::Has(TEXT("Ancestor.") + Page.Ancestor));
	}
	for (const FDabdabaStoryChoiceRow& Choice : DabdabaStoryTests::LoadRows<FDabdabaStoryChoiceRow>(*this, TEXT("CampaignChoices.json")))
	{
		TestTrue(*Choice.Id, DabdabaText::Has(TEXT("Choice.") + Choice.Id) && Choice.GetOptions().Num() >= 2);
		for (const FName Option : Choice.GetOptions())
		{
			TestTrue(*(Choice.Id + TEXT(" option")), DabdabaText::Has(FString::Printf(TEXT("Choice.%s.%s"), *Choice.Id, *Option.ToString())));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaStoryStateTest, "Dabdaba.Story.SavedStateParses", DabdabaStoryTests::Flags)
bool FDabdabaStoryStateTest::RunTest(const FString&)
{
	const TSharedPtr<FJsonObject> Json = DabdabaStoryTests::Parse(TEXT(R"({"is_hero":false,"online_city":true,"bahi_app":true,"done":["p1_platform_1"],"pages":["bahi_vasu"],
		"active":[{"mission_id":"p2_first_fare","objectives":{"p2_o1":3},"checkpoint":null}],"choices":{"copper_plate":"refuse"}})"));
	if (!TestTrue(TEXT("Test JSON"), Json.IsValid()))
	{
		return false;
	}
	const FDabdabaStoryState State = FDabdabaStoryState::FromJson(*Json);
	TestTrue(TEXT("Flags"), !State.bIsHero && State.bOnlineCity && State.bBahiApp);
	TestTrue(TEXT("Lists"), State.Done.Contains(FName(TEXT("p1_platform_1"))) && State.Pages.Contains(FName(TEXT("bahi_vasu"))));
	const TMap<FName, int32>* Running = State.Active.Find(FName(TEXT("p2_first_fare")));
	TestTrue(TEXT("Progress"), Running && Running->FindRef(FName(TEXT("p2_o1"))) == 3);
	TestEqual(TEXT("Choice"), State.Choices.FindRef(FName(TEXT("copper_plate"))), FName(TEXT("refuse")));

	const TSharedPtr<FJsonObject> Page = DabdabaStoryTests::Parse(TEXT(R"({"hero_name":"Asha","entries":[{"entry_id":"arrived_in_city","created_ms":1766102400000},{"created_ms":5}]})"));
	const TArray<UDabdabaBahiApp::FEntry> Entries = UDabdabaBahiApp::ParseEntries(*Page);
	TestTrue(TEXT("Own page"), Entries.Num() == 1 && Entries[0].Id == TEXT("arrived_in_city") && Entries[0].When.GetYear() == 2025);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaStoryApartTest, "Dabdaba.Story.ThePrologueIsPrivate", DabdabaStoryTests::Flags)
bool FDabdabaStoryApartTest::RunTest(const FString&)
{
	ADabdabaPlayerState* Newcomer = NewObject<ADabdabaPlayerState>();
	ADabdabaPlayerState* Other = NewObject<ADabdabaPlayerState>();
	TestFalse(TEXT("The city is shared"), UDabdabaStoryDirector::AreApart(Newcomer, Other));
	Newcomer->SetInPrologue(true);
	TestTrue(TEXT("Apart both ways"), UDabdabaStoryDirector::AreApart(Newcomer, Other) && UDabdabaStoryDirector::AreApart(Other, Newcomer));
	TestFalse(TEXT("Never from oneself, or from a person of the story"), UDabdabaStoryDirector::AreApart(Newcomer, Newcomer) || UDabdabaStoryDirector::AreApart(Newcomer, nullptr));
	return true;
}

#endif
