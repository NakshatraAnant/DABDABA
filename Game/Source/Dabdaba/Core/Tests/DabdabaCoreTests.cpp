// Copyright DABDABA. All rights reserved.

#include "Core/DabdabaComponentInjection.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Core/Tests/DabdabaCoreTestTypes.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaContentBuildTest, "Dabdaba.Core.Content.BuildFromGeneratedJson",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FDabdabaContentBuildTest::RunTest(const FString&)
{
	const FString Json = TEXT(R"([
		{"Name":"food_chai","DisplayName":"Chai","Price":15,"Rate":0.5,"bEnabled":true,"Tags":["drink","hot"]},
		{"Name":"food_vada_pav","DisplayName":"Vada pav","Price":20,"Rate":1.0,"bEnabled":false,"Tags":[]}
	])");
	TArray<FString> Problems;
	UDataTable* Table = UDabdabaContentSubsystem::BuildTableFromJson(GetTransientPackage(), FDabdabaCoreTestRow::StaticStruct(), Json, TEXT("DT_Test"), Problems);
	TestNotNull(TEXT("table built"), Table);
	if (!Table)
	{
		return false;
	}
	TestEqual(TEXT("no problems"), Problems.Num(), 0);
	const FDabdabaCoreTestRow* Chai = Table->FindRow<FDabdabaCoreTestRow>(TEXT("food_chai"), TEXT("test"));
	TestNotNull(TEXT("chai row"), Chai);
	if (Chai)
	{
		TestEqual(TEXT("chai price"), Chai->Price, 15);
		TestEqual(TEXT("chai tags"), Chai->Tags.Num(), 2);
		TestTrue(TEXT("chai enabled"), Chai->bEnabled);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaContentEmptyTest, "Dabdaba.Core.Content.RejectsEmptyTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FDabdabaContentEmptyTest::RunTest(const FString&)
{
	TArray<FString> Problems;
	UDataTable* Table = UDabdabaContentSubsystem::BuildTableFromJson(GetTransientPackage(), FDabdabaCoreTestRow::StaticStruct(), TEXT("[]"), TEXT("DT_Empty"), Problems);
	TestNull(TEXT("empty table rejected"), Table);
	TestTrue(TEXT("problem reported"), Problems.Num() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaInjectionNetModeTest, "Dabdaba.Core.Injection.NetModes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FDabdabaInjectionNetModeTest::RunTest(const FString&)
{
	using S = UDabdabaComponentInjectionSubsystem;
	TestTrue(TEXT("server comp on dedicated"), S::AppliesToNetMode(EDabdabaInjectWhere::Server, NM_DedicatedServer));
	TestTrue(TEXT("server comp on listen"), S::AppliesToNetMode(EDabdabaInjectWhere::Server, NM_ListenServer));
	TestFalse(TEXT("server comp not on client"), S::AppliesToNetMode(EDabdabaInjectWhere::Server, NM_Client));
	TestFalse(TEXT("client comp not on dedicated"), S::AppliesToNetMode(EDabdabaInjectWhere::Client, NM_DedicatedServer));
	TestTrue(TEXT("client comp on client"), S::AppliesToNetMode(EDabdabaInjectWhere::Client, NM_Client));
	TestTrue(TEXT("everywhere"), S::AppliesToNetMode(EDabdabaInjectWhere::Everywhere, NM_DedicatedServer));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaGameTimeTest, "Dabdaba.Core.Time.FourHourDay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FDabdabaGameTimeTest::RunTest(const FString&)
{
	// 2026-06-14 00:00 IST, a Sunday in the monsoon.
	const int64 MidnightIst = FDateTime(2026, 6, 13, 18, 30, 0).ToUnixTimestamp();
	const FDabdabaGameTime Midnight = UDabdabaTimeSubsystem::ToGameTime(MidnightIst);
	TestEqual(TEXT("day"), Midnight.Day, 14);
	TestEqual(TEXT("hour"), Midnight.Hour, 0);
	TestEqual(TEXT("weekday sunday"), Midnight.Weekday, 6);
	TestEqual(TEXT("monsoon"), Midnight.Season, EDabdabaSeason::Monsoon);
	TestEqual(TEXT("one real hour is a quarter day"), UDabdabaTimeSubsystem::ToGameTime(MidnightIst + 3600).Hour, 6);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
