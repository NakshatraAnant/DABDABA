// Copyright DABDABA. All rights reserved.

#include "Misc/AutomationTest.h"
#include "Phone/DabdabaPhoneTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	FDabdabaPhoneNotification MakePhoneNote(const TCHAR* App, const TCHAR* Title, EDabdabaNotificationSeverity Severity = EDabdabaNotificationSeverity::Info)
	{
		FDabdabaPhoneNotification Out;
		Out.App = App;
		Out.Title = FText::FromString(Title);
		Out.Severity = Severity;
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaNotificationQueueTest, "Dabdaba.Phone.NotificationQueue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDabdabaNotificationQueueTest::RunTest(const FString&)
{
	FDabdabaNotificationQueue Queue;
	const int32 First = Queue.Push(MakePhoneNote(TEXT("jobs"), TEXT("Shift")), 10.0);
	const int32 Second = Queue.Push(MakePhoneNote(TEXT("bank"), TEXT("Rent")), 10.1);
	TestTrue(TEXT("ids given"), First > 0 && Second > First);
	TestEqual(TEXT("repeat within 2 s is dropped"), Queue.Push(MakePhoneNote(TEXT("bank"), TEXT("Rent")), 11.0), 0);

	const FDabdabaPhoneNotificationEntry* Banner = Queue.GetBanner(10.2);
	TestTrue(TEXT("first in, first shown"), Banner && Banner->Id == First);
	Banner = Queue.GetBanner(13.0);
	TestTrue(TEXT("stays for 4 s"), Banner && Banner->Id == First);
	Banner = Queue.GetBanner(14.3);
	TestTrue(TEXT("then the next"), Banner && Banner->Id == Second);

	const int32 Urgent = Queue.Push(MakePhoneNote(TEXT("police"), TEXT("Warrant"), EDabdabaNotificationSeverity::Urgent), 15.0);
	Banner = Queue.GetBanner(15.0);
	TestTrue(TEXT("urgent interrupts"), Banner && Banner->Id == Urgent);
	TestTrue(TEXT("police goes to Kaagaz"), Banner && Banner->Notification.App == DabdabaPhoneApps::Kaagaz);
	TestNull(TEXT("banner ends"), Queue.GetBanner(19.1));

	TestEqual(TEXT("unread"), Queue.CountUnread(), 3);
	Queue.MarkAppRead(DabdabaPhoneApps::Bank);
	TestEqual(TEXT("bank read"), Queue.CountUnread(DabdabaPhoneApps::Bank), 0);
	for (int32 Index = 0; Index < 80; ++Index)
	{
		Queue.Push(MakePhoneNote(TEXT("chirp"), *FString::FromInt(Index)), 20.0 + Index);
	}
	TestEqual(TEXT("history is capped"), Queue.GetHistory().Num(), FDabdabaNotificationQueue::MaxHistory);
	TestNotNull(TEXT("expired waiting entries are skipped"), Queue.GetBanner(200.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaPhoneRoutingTest, "Dabdaba.Phone.AppRouting",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FDabdabaPhoneRoutingTest::RunTest(const FString&)
{
	for (const FName App : DabdabaPhoneApps::All())
	{
		TestEqual(TEXT("installed apps route to themselves"), DabdabaPhoneApps::Resolve(App), App);
	}
	TestEqual(TEXT("unknown goes to Messages"), DabdabaPhoneApps::Resolve(TEXT("nonsense")), DabdabaPhoneApps::Messages);
	return true;
}

#endif
