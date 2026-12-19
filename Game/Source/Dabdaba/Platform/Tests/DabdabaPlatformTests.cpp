// Copyright DABDABA. All rights reserved.

#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Platform/DabdabaConsentSubsystem.h"
#include "Platform/DabdabaAdsSubsystem.h"
#include "Platform/DabdabaAnalyticsSubsystem.h"
#include "Platform/DabdabaGraphicsTierSubsystem.h"
#include "Platform/DabdabaIntegritySubsystem.h"
#include "Platform/DabdabaPlatformTypes.h"
#include "Platform/DabdabaRemoteConfigSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags DabdabaPlatformTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	FDabdabaDeviceTierRow MakeTier(int32 Index, float Ram, float Bench, TArray<FString> Hints)
	{
		FDabdabaDeviceTierRow Row;
		Row.TierIndex = Index;
		Row.MinRamGb = Ram;
		Row.BenchmarkMinP10Fps = Bench;
		Row.ChipsetHints = MoveTemp(Hints);
		return Row;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaTierSelectionTest, "Dabdaba.Platform.TierSelection", DabdabaPlatformTestFlags)
bool FDabdabaTierSelectionTest::RunTest(const FString&)
{
	const FDabdabaDeviceTierRow Standard = MakeTier(0, 4.f, 0.f, {TEXT("sm6")});
	const FDabdabaDeviceTierRow High = MakeTier(1, 6.f, 26.f, {TEXT("sm7325")});
	const FDabdabaDeviceTierRow Ultra = MakeTier(2, 8.f, 27.f, {TEXT("sm8650")});
	const TArray<const FDabdabaDeviceTierRow*> Rows = {&Standard, &High, &Ultra};

	TestEqual(TEXT("4 GB is Standard"), UDabdabaGraphicsTierSubsystem::ChooseTier(3.7f, TEXT(""), true, false, 0.f, Rows), EDabdabaGraphicsTier::Standard);
	TestEqual(TEXT("12 GB flagship is Ultra"), UDabdabaGraphicsTierSubsystem::ChooseTier(11.6f, TEXT("SM8650"), true, false, 0.f, Rows), EDabdabaGraphicsTier::Ultra);
	TestEqual(TEXT("8 GB budget chipset is lowered"), UDabdabaGraphicsTierSubsystem::ChooseTier(8.f, TEXT("sm6375"), true, false, 0.f, Rows), EDabdabaGraphicsTier::Standard);
	TestEqual(TEXT("slow benchmark lowers Ultra"), UDabdabaGraphicsTierSubsystem::ChooseTier(12.f, TEXT("sm8650"), true, true, 20.f, Rows), EDabdabaGraphicsTier::Standard);
	TestEqual(TEXT("no Vulkan runs Standard"), UDabdabaGraphicsTierSubsystem::ChooseTier(12.f, TEXT("sm8650"), false, false, 0.f, Rows), EDabdabaGraphicsTier::Standard);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaAnalyticsNameTest, "Dabdaba.Platform.AnalyticsNames", DabdabaPlatformTestFlags)
bool FDabdabaAnalyticsNameTest::RunTest(const FString&)
{
	TestEqual(TEXT("plain"), UDabdabaAnalyticsSubsystem::SanitiseName(TEXT("shift_end")), FString(TEXT("shift_end")));
	TestEqual(TEXT("dots and spaces"), UDabdabaAnalyticsSubsystem::SanitiseName(TEXT("job.auto driver")), FString(TEXT("job_auto_driver")));
	TestEqual(TEXT("leading digits"), UDabdabaAnalyticsSubsystem::SanitiseName(TEXT("9lives")), FString(TEXT("lives")));
	TestEqual(TEXT("reserved prefix"), UDabdabaAnalyticsSubsystem::SanitiseName(TEXT("firebase_x")), FString(TEXT("b_firebase_x")));
	TestEqual(TEXT("40 chars"), UDabdabaAnalyticsSubsystem::SanitiseName(FString::ChrN(60, TEXT('a'))).Len(), 40);
	TestEqual(TEXT("value 100 chars"), UDabdabaAnalyticsSubsystem::SanitiseValue(FString::ChrN(150, TEXT('v'))).Len(), 100);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaAgeClassifyTest, "Dabdaba.Platform.AgeSignals", DabdabaPlatformTestFlags)
bool FDabdabaAgeClassifyTest::RunTest(const FString&)
{
	TestEqual(TEXT("adult"), UDabdabaIntegritySubsystem::Classify(true, false, 18, 0), EDabdabaAgeVerification::VerifiedAdult);
	TestEqual(TEXT("under 18"), UDabdabaIntegritySubsystem::Classify(true, false, 16, 17), EDabdabaAgeVerification::Under18);
	TestEqual(TEXT("supervised child"), UDabdabaIntegritySubsystem::Classify(false, true, 13, 15), EDabdabaAgeVerification::Under18);
	TestEqual(TEXT("supervised without a range"), UDabdabaIntegritySubsystem::Classify(false, true, 0, 0), EDabdabaAgeVerification::Under18);
	TestEqual(TEXT("a range that touches 18 proves nothing"), UDabdabaIntegritySubsystem::Classify(true, false, 16, 20), EDabdabaAgeVerification::Unknown);
	for (const EDabdabaAgeVerification Each : {EDabdabaAgeVerification::Unknown, EDabdabaAgeVerification::VerifiedAdult, EDabdabaAgeVerification::Under18})
	{
		TestEqual(TEXT("four characters keep the nonce valid base64"), FCString::Strlen(UDabdabaIntegritySubsystem::NonceCode(Each)), 4);
	}
	TestEqual(TEXT("unverified"), UDabdabaIntegritySubsystem::Classify(false, false, 25, 30), EDabdabaAgeVerification::Unknown);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaRemoteConfigValuesTest, "Dabdaba.Platform.RemoteConfigValues", DabdabaPlatformTestFlags)
bool FDabdabaRemoteConfigValuesTest::RunTest(const FString&)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage());
	UDabdabaRemoteConfigSubsystem* Config = NewObject<UDabdabaRemoteConfigSubsystem>(GameInstance);
	Config->ApplyValues({{TEXT("ads.daily_max"), TEXT("3")}, {TEXT("event.scale"), TEXT("1.5")}, {TEXT("chat.enabled"), TEXT("true")}, {TEXT("motd"), TEXT("Namaste")}}, true);
	TestEqual(TEXT("int"), Config->GetInt(TEXT("ads.daily_max"), 5), 3);
	TestEqual(TEXT("float"), Config->GetFloat(TEXT("event.scale"), 1.f), 1.5f);
	TestTrue(TEXT("bool"), Config->GetBool(TEXT("chat.enabled"), false));
	TestEqual(TEXT("string"), Config->GetString(TEXT("motd"), FString()), FString(TEXT("Namaste")));
	TestEqual(TEXT("missing int"), Config->GetInt(TEXT("missing"), 7), 7);
	TestEqual(TEXT("bad int keeps default"), Config->GetInt(TEXT("motd"), 9), 9);
	Config->ApplyValues({{TEXT("motd"), TEXT("Phir milenge")}}, true);
	TestFalse(TEXT("replace all drops old keys"), Config->HasKey(TEXT("ads.daily_max")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaConsentTest, "Dabdaba.Platform.Consent", DabdabaPlatformTestFlags)

bool FDabdabaConsentTest::RunTest(const FString&)
{
	FDabdabaConsentState All;
	All.bDecided = true;
	All.bAnalytics = true;
	All.bCrashReports = true;
	All.bPersonalisedAds = true;
	const FDabdabaConsentState SignedIn = UDabdabaConsentSubsystem::ComputeEffective(All, true);
	TestTrue(TEXT("the player's choice counts"), SignedIn.bAnalytics && SignedIn.bCrashReports && SignedIn.bPersonalisedAds);
	const FDabdabaConsentState Refused = UDabdabaConsentSubsystem::ComputeEffective(FDabdabaConsentState(), true);
	TestFalse(TEXT("nothing without a yes"), Refused.bAnalytics || Refused.bCrashReports || Refused.bPersonalisedAds);
	const FDabdabaConsentState SignedOut = UDabdabaConsentSubsystem::ComputeEffective(All, false);
	TestFalse(TEXT("nothing while signed out"), SignedOut.bAnalytics || SignedOut.bCrashReports || SignedOut.bPersonalisedAds);
	TestFalse(TEXT("launch build carries no ads"), UDabdabaPlatformSettings::Get()->bIncludeRewardedAds);
	TestFalse(TEXT("the remote switch alone cannot turn ads on"), UDabdabaAdsSubsystem::ComputeEnabled(false, true));
	TestFalse(TEXT("nor can the build alone"), UDabdabaAdsSubsystem::ComputeEnabled(true, false));
	return true;
}

#endif
