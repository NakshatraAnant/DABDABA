// Copyright [Working title]. All rights reserved.

#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Platform/BharatConsentSubsystem.h"
#include "Platform/BharatAnalyticsSubsystem.h"
#include "Platform/BharatGraphicsTierSubsystem.h"
#include "Platform/BharatIntegritySubsystem.h"
#include "Platform/BharatPlatformTypes.h"
#include "Platform/BharatRemoteConfigSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags BharatPlatformTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	FBharatDeviceTierRow MakeTier(int32 Index, float Ram, float Bench, TArray<FString> Hints)
	{
		FBharatDeviceTierRow Row;
		Row.TierIndex = Index;
		Row.MinRamGb = Ram;
		Row.BenchmarkMinP10Fps = Bench;
		Row.ChipsetHints = MoveTemp(Hints);
		return Row;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatTierSelectionTest, "Bharat.Platform.TierSelection", BharatPlatformTestFlags)
bool FBharatTierSelectionTest::RunTest(const FString&)
{
	const FBharatDeviceTierRow Standard = MakeTier(0, 4.f, 0.f, {TEXT("sm6")});
	const FBharatDeviceTierRow High = MakeTier(1, 6.f, 26.f, {TEXT("sm7325")});
	const FBharatDeviceTierRow Ultra = MakeTier(2, 8.f, 27.f, {TEXT("sm8650")});
	const TArray<const FBharatDeviceTierRow*> Rows = {&Standard, &High, &Ultra};

	TestEqual(TEXT("4 GB is Standard"), UBharatGraphicsTierSubsystem::ChooseTier(3.7f, TEXT(""), true, false, 0.f, Rows), EBharatGraphicsTier::Standard);
	TestEqual(TEXT("12 GB flagship is Ultra"), UBharatGraphicsTierSubsystem::ChooseTier(11.6f, TEXT("SM8650"), true, false, 0.f, Rows), EBharatGraphicsTier::Ultra);
	TestEqual(TEXT("8 GB budget chipset is lowered"), UBharatGraphicsTierSubsystem::ChooseTier(8.f, TEXT("sm6375"), true, false, 0.f, Rows), EBharatGraphicsTier::Standard);
	TestEqual(TEXT("slow benchmark lowers Ultra"), UBharatGraphicsTierSubsystem::ChooseTier(12.f, TEXT("sm8650"), true, true, 20.f, Rows), EBharatGraphicsTier::Standard);
	TestEqual(TEXT("no Vulkan runs Standard"), UBharatGraphicsTierSubsystem::ChooseTier(12.f, TEXT("sm8650"), false, false, 0.f, Rows), EBharatGraphicsTier::Standard);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatAnalyticsNameTest, "Bharat.Platform.AnalyticsNames", BharatPlatformTestFlags)
bool FBharatAnalyticsNameTest::RunTest(const FString&)
{
	TestEqual(TEXT("plain"), UBharatAnalyticsSubsystem::SanitiseName(TEXT("shift_end")), FString(TEXT("shift_end")));
	TestEqual(TEXT("dots and spaces"), UBharatAnalyticsSubsystem::SanitiseName(TEXT("job.auto driver")), FString(TEXT("job_auto_driver")));
	TestEqual(TEXT("leading digits"), UBharatAnalyticsSubsystem::SanitiseName(TEXT("9lives")), FString(TEXT("lives")));
	TestEqual(TEXT("reserved prefix"), UBharatAnalyticsSubsystem::SanitiseName(TEXT("firebase_x")), FString(TEXT("b_firebase_x")));
	TestEqual(TEXT("40 chars"), UBharatAnalyticsSubsystem::SanitiseName(FString::ChrN(60, TEXT('a'))).Len(), 40);
	TestEqual(TEXT("value 100 chars"), UBharatAnalyticsSubsystem::SanitiseValue(FString::ChrN(150, TEXT('v'))).Len(), 100);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatAgeClassifyTest, "Bharat.Platform.AgeSignals", BharatPlatformTestFlags)
bool FBharatAgeClassifyTest::RunTest(const FString&)
{
	TestEqual(TEXT("adult"), UBharatIntegritySubsystem::Classify(true, false, 18, 0), EBharatAgeVerification::VerifiedAdult);
	TestEqual(TEXT("minor"), UBharatIntegritySubsystem::Classify(true, false, 16, 17), EBharatAgeVerification::VerifiedMinor);
	TestEqual(TEXT("supervised"), UBharatIntegritySubsystem::Classify(false, true, 13, 15), EBharatAgeVerification::Supervised);
	TestEqual(TEXT("unverified"), UBharatIntegritySubsystem::Classify(false, false, 25, 30), EBharatAgeVerification::Unknown);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatRemoteConfigValuesTest, "Bharat.Platform.RemoteConfigValues", BharatPlatformTestFlags)
bool FBharatRemoteConfigValuesTest::RunTest(const FString&)
{
	UGameInstance* GameInstance = NewObject<UGameInstance>(GetTransientPackage());
	UBharatRemoteConfigSubsystem* Config = NewObject<UBharatRemoteConfigSubsystem>(GameInstance);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatMinorConsentTest, "Bharat.Platform.MinorsAreNeverTracked", BharatPlatformTestFlags)

bool FBharatMinorConsentTest::RunTest(const FString&)
{
	FBharatConsentState All;
	All.bDecided = true;
	All.bAnalytics = true;
	All.bCrashReports = true;
	All.bPersonalisedAds = true;
	const FBharatConsentState Adult = UBharatConsentSubsystem::ComputeEffective(All, true, true);
	TestTrue(TEXT("an adult's choice counts"), Adult.bAnalytics && Adult.bCrashReports && Adult.bPersonalisedAds);
	const FBharatConsentState Minor = UBharatConsentSubsystem::ComputeEffective(All, true, false);
	TestFalse(TEXT("no analytics for a minor"), Minor.bAnalytics);
	TestFalse(TEXT("no ad personalisation for a minor"), Minor.bPersonalisedAds);
	TestTrue(TEXT("crash reports follow the choice"), Minor.bCrashReports);
	const FBharatConsentState SignedOut = UBharatConsentSubsystem::ComputeEffective(All, false, true);
	TestFalse(TEXT("nothing while signed out"), SignedOut.bAnalytics || SignedOut.bCrashReports || SignedOut.bPersonalisedAds);
	TestTrue(TEXT("19 this year is surely an adult"), UBharatConsentSubsystem::IsAdultBirthYear(2007, 2026));
	TestFalse(TEXT("18 this year may still be 17"), UBharatConsentSubsystem::IsAdultBirthYear(2008, 2026));
	TestFalse(TEXT("unknown age is not adult"), UBharatConsentSubsystem::IsAdultBirthYear(0, 2026));
	return true;
}

#endif
