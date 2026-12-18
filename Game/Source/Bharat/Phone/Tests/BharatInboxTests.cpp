// Copyright [Working title]. All rights reserved.

#include "Misc/AutomationTest.h"
#include "Phone/BharatInboxSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatInboxParseTest, "Bharat.Phone.InboxParsing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FBharatInboxParseTest::RunTest(const FString&)
{
	const FString Json = TEXT(R"({"notifications":[
		{"id":"n1","subject":"Flashback invite","content":"{\"session_id\":\"s-9\",\"mission_id\":\"quit_india_secret_radio\"}","code":110},
		{"id":"n2","subject":"You are muted","content":"{\"reason\":\"spam\",\"until_ms\":1800000000000}","code":102}],"cacheable_cursor":"c"})");
	TArray<FBharatInboxItem> Items;
	FString Cursor;
	TestTrue(TEXT("parses"), UBharatInboxSubsystem::ParseList(Json, Items, Cursor));
	if (!TestEqual(TEXT("two items"), Items.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("session id"), Items[0].SessionId, FString(TEXT("s-9")));
	TestEqual(TEXT("invite opens history"), UBharatInboxSubsystem::ToPhone(Items[0]).App, BharatPhoneApps::History);
	TestEqual(TEXT("mute end"), Items[1].UntilUnix, static_cast<int64>(1800000000));
	TestEqual(TEXT("mute is urgent"), UBharatInboxSubsystem::ToPhone(Items[1]).Severity, EBharatNotificationSeverity::Urgent);
	TestTrue(TEXT("empty inbox"), UBharatInboxSubsystem::ParseList(TEXT("{}"), Items, Cursor) && Items.Num() == 0);
	return true;
}

#endif
