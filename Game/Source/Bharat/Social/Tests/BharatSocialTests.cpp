// Copyright [Working title]. All rights reserved.

#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Social/BharatSocialComponent.h"
#include "Social/BharatChatSubsystem.h"
#include "Social/BharatReplayClipSubsystem.h"
#include "Social/BharatVoiceSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags BharatSocialTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatChatFilterWrapperTest, "Bharat.Social.ChatFilter", BharatSocialTestFlags)
bool FBharatChatFilterWrapperTest::RunTest(const FString&)
{
	FString Out;
	TestTrue(TEXT("plain message passes"), UBharatChatSubsystem::FilterText(TEXT("Namaste, auto chahiye?"), true, Out));
	TestEqual(TEXT("unchanged"), Out, FString(TEXT("Namaste, auto chahiye?")));
	const FString Hindi = TEXT("नमस्ते");
	TestTrue(TEXT("Devanagari passes"), UBharatChatSubsystem::FilterText(Hindi, true, Out));
	TestEqual(TEXT("Devanagari survives UTF-8"), Out, Hindi);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatClipBufferTest, "Bharat.Social.ReportClipWindow", BharatSocialTestFlags)
bool FBharatClipBufferTest::RunTest(const FString&)
{
	FBharatClipBuffer Buffer;
	for (int32 Second = 0; Second <= 100; ++Second)
	{
		FBharatClipFrame Frame;
		Frame.TimeSeconds = Second;
		Frame.Players.Add(TEXT("reporter")).Location = FVector(0, 0, 0);
		Frame.Players.Add(TEXT("target")).Location = FVector(500, 0, 0);
		Frame.Players.Add(TEXT("far")).Location = FVector(1e6, 0, 0);
		Buffer.Add(MoveTemp(Frame));
	}
	TestEqual(TEXT("60 s window"), Buffer.Num(), 61);
	const TArray<FBharatClipFrame> Clip = Buffer.Extract(100.0, TEXT("reporter"), TEXT("target"), 10000.0);
	TestEqual(TEXT("frames"), Clip.Num(), 61);
	TestTrue(TEXT("has both"), Clip[0].Players.Contains(TEXT("reporter")) && Clip[0].Players.Contains(TEXT("target")));
	TestFalse(TEXT("distant players are left out"), Clip[0].Players.Contains(TEXT("far")));
	const FString Json = UBharatReplayClipSubsystem::ToJson(Clip, TEXT("reporter"), TEXT("target"), {TEXT("10:00 A: hello")});
	TestTrue(TEXT("the chat log names its origin"), Json.Contains(TEXT("reporter_client")));
	TestTrue(TEXT("chat attached"), Json.Contains(TEXT("10:00 A: hello")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatClipRetentionTest, "Bharat.Social.ReportClipRetention", BharatSocialTestFlags)
bool FBharatClipRetentionTest::RunTest(const FString&)
{
	const FString Directory = FPaths::AutomationTransientDir() / TEXT("Clips");
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	FFileHelper::SaveStringToFile(TEXT("{}"), *(Directory / TEXT("clip_a.json")));
	FFileHelper::SaveStringToFile(TEXT("{}"), *(Directory / TEXT("notes.json")));
	TestEqual(TEXT("fresh clips stay"), UBharatReplayClipSubsystem::DeleteExpiredClips(Directory, FDateTime::UtcNow()), 0);
	TestEqual(TEXT("clips go after 30 days"), UBharatReplayClipSubsystem::DeleteExpiredClips(Directory, FDateTime::UtcNow() + FTimespan::FromDays(31)), 1);
	TestTrue(TEXT("other files are untouched"), FPaths::FileExists(Directory / TEXT("notes.json")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatVoiceStatusTest, "Bharat.Social.VoiceStatusText", BharatSocialTestFlags)
bool FBharatVoiceStatusTest::RunTest(const FString&)
{
	TestEqual(TEXT("age check is explained"), UBharatVoiceSubsystem::GetStatusKey(EBharatVoiceStatus::NeedsAgeCheck), FName(TEXT("Voice.Status.NeedsAgeCheck")));
	FBharatNullVoiceProvider Null;
	Null.Join({TEXT("room"), TEXT("me"), TEXT("token")});
	TestFalse(TEXT("null transport never connects"), Null.IsConnected());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatTalkExchangeTest, "Bharat.Social.TalkCountsOnlyWhenBothAgree", BharatSocialTestFlags)

bool FBharatTalkExchangeTest::RunTest(const FString&)
{
	TestTrue(TEXT("spoken and heard close by"), UBharatSocialComponent::IsRealExchange(100.0, 103.0, 500.0));
	TestFalse(TEXT("heard but never spoken"), UBharatSocialComponent::IsRealExchange(-1000.0, 103.0, 500.0));
	TestFalse(TEXT("too long apart"), UBharatSocialComponent::IsRealExchange(100.0, 140.0, 500.0));
	TestFalse(TEXT("across the city"), UBharatSocialComponent::IsRealExchange(100.0, 101.0, 50000.0));
	return true;
}

#endif
