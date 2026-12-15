// Copyright [Working title]. All rights reserved.

#include "Core/BharatComponentInjection.h"
#include "Core/BharatContentSubsystem.h"
#include "Core/BharatTimeSubsystem.h"
#include "Core/Tests/BharatCoreTestTypes.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatContentBuildTest, "Bharat.Core.Content.BuildFromGeneratedJson",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FBharatContentBuildTest::RunTest(const FString&)
{
	const FString Json = TEXT(R"([
		{"Name":"food_chai","DisplayName":"Chai","Price":15,"Rate":0.5,"bEnabled":true,"Tags":["drink","hot"]},
		{"Name":"food_vada_pav","DisplayName":"Vada pav","Price":20,"Rate":1.0,"bEnabled":false,"Tags":[]}
	])");
	TArray<FString> Problems;
	UDataTable* Table = UBharatContentSubsystem::BuildTableFromJson(GetTransientPackage(), FBharatCoreTestRow::StaticStruct(), Json, TEXT("DT_Test"), Problems);
	TestNotNull(TEXT("table built"), Table);
	if (!Table)
	{
		return false;
	}
	TestEqual(TEXT("no problems"), Problems.Num(), 0);
	const FBharatCoreTestRow* Chai = Table->FindRow<FBharatCoreTestRow>(TEXT("food_chai"), TEXT("test"));
	TestNotNull(TEXT("chai row"), Chai);
	if (Chai)
	{
		TestEqual(TEXT("chai price"), Chai->Price, 15);
		TestEqual(TEXT("chai tags"), Chai->Tags.Num(), 2);
		TestTrue(TEXT("chai enabled"), Chai->bEnabled);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatContentEmptyTest, "Bharat.Core.Content.RejectsEmptyTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FBharatContentEmptyTest::RunTest(const FString&)
{
	TArray<FString> Problems;
	UDataTable* Table = UBharatContentSubsystem::BuildTableFromJson(GetTransientPackage(), FBharatCoreTestRow::StaticStruct(), TEXT("[]"), TEXT("DT_Empty"), Problems);
	TestNull(TEXT("empty table rejected"), Table);
	TestTrue(TEXT("problem reported"), Problems.Num() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatInjectionNetModeTest, "Bharat.Core.Injection.NetModes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FBharatInjectionNetModeTest::RunTest(const FString&)
{
	using S = UBharatComponentInjectionSubsystem;
	TestTrue(TEXT("server comp on dedicated"), S::AppliesToNetMode(EBharatInjectWhere::Server, NM_DedicatedServer));
	TestTrue(TEXT("server comp on listen"), S::AppliesToNetMode(EBharatInjectWhere::Server, NM_ListenServer));
	TestFalse(TEXT("server comp not on client"), S::AppliesToNetMode(EBharatInjectWhere::Server, NM_Client));
	TestFalse(TEXT("client comp not on dedicated"), S::AppliesToNetMode(EBharatInjectWhere::Client, NM_DedicatedServer));
	TestTrue(TEXT("client comp on client"), S::AppliesToNetMode(EBharatInjectWhere::Client, NM_Client));
	TestTrue(TEXT("everywhere"), S::AppliesToNetMode(EBharatInjectWhere::Everywhere, NM_DedicatedServer));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatGameTimeTest, "Bharat.Core.Time.FourHourDay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FBharatGameTimeTest::RunTest(const FString&)
{
	// 2026-06-14 00:00 IST, a Sunday in the monsoon.
	const int64 MidnightIst = FDateTime(2026, 6, 13, 18, 30, 0).ToUnixTimestamp();
	const FBharatGameTime Midnight = UBharatTimeSubsystem::ToGameTime(MidnightIst);
	TestEqual(TEXT("day"), Midnight.Day, 14);
	TestEqual(TEXT("hour"), Midnight.Hour, 0);
	TestEqual(TEXT("weekday sunday"), Midnight.Weekday, 6);
	TestEqual(TEXT("monsoon"), Midnight.Season, EBharatSeason::Monsoon);
	TestEqual(TEXT("one real hour is a quarter day"), UBharatTimeSubsystem::ToGameTime(MidnightIst + 3600).Hour, 6);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
