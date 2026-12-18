// Copyright [Working title]. All rights reserved.

#include "Backend/BharatBackendJson.h"
#include "Dom/JsonObject.h"
#include "LiveOps/BharatLiveOpsSubsystem.h"
#include "LiveOps/BharatStoreSubsystem.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags BharatLiveOpsTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatEventScheduleTest, "Bharat.LiveOps.EventSchedule", BharatLiveOpsTestFlags)
bool FBharatEventScheduleTest::RunTest(const FString&)
{
	// Monday 2027-11-01 00:00 IST.
	const int64 Monday = FDateTime(2027, 11, 1).ToUnixTimestamp() - UBharatLiveOpsSubsystem::IstOffsetSeconds;
	TestEqual(TEXT("Monday is 0"), UBharatLiveOpsSubsystem::IstWeekday(Monday), 0);
	TestEqual(TEXT("a second earlier is Sunday"), UBharatLiveOpsSubsystem::IstWeekday(Monday - 1), 6);

	FBharatLiveEventRow Daily;
	Daily.Id = TEXT("evening");
	Daily.Kind = TEXT("daily");
	Daily.StartHourIst = 21;
	Daily.DurationMinutes = 45;
	Daily.Variants = {TEXT("a"), TEXT("b"), TEXT("c")};
	const TArray<FBharatEventOccurrence> Week = UBharatLiveOpsSubsystem::ExpandRow(Daily, Monday, Monday + 7 * 86400);
	TestEqual(TEXT("seven evenings"), Week.Num(), 7);
	TestEqual(TEXT("21:00 IST"), Week[0].StartUnix, Monday + 21 * 3600);
	TestEqual(TEXT("same variant everywhere"), Week[0].Variant, UBharatLiveOpsSubsystem::ExpandRow(Daily, Monday, Monday + 86400)[0].Variant);
	TestEqual(TEXT("still listed while running"), UBharatLiveOpsSubsystem::ExpandRow(Daily, Monday + 21 * 3600 + 600, Monday + 21 * 3600 + 601).Num(), 1);

	FBharatLiveEventRow Weekend = Daily;
	Weekend.Kind = TEXT("weekly");
	Weekend.Weekday = 4;
	Weekend.StartHourIst = 18;
	Weekend.DurationMinutes = 3240;
	const TArray<FBharatEventOccurrence> Sunday = UBharatLiveOpsSubsystem::ExpandRow(Weekend, Monday + 6 * 86400, Monday + 6 * 86400 + 1);
	TestTrue(TEXT("a Friday event is still on at Sunday midnight"), Sunday.Num() == 1 && Sunday[0].IsActive(Monday + 6 * 86400));

	FBharatLiveEventRow Season;
	Season.Id = TEXT("s1");
	Season.Kind = TEXT("season");
	Season.StartDate = TEXT("2027-11-01");
	Season.EndDate = TEXT("2027-11-07");
	TestEqual(TEXT("not before"), UBharatLiveOpsSubsystem::ExpandRow(Season, Monday - 10, Monday - 1).Num(), 0);
	TestEqual(TEXT("last day included"), UBharatLiveOpsSubsystem::ExpandRow(Season, Monday + 7 * 86400 - 1, Monday + 7 * 86400).Num(), 1);
	int64 Day = 0;
	TestFalse(TEXT("bad dates are refused"), UBharatLiveOpsSubsystem::ParseIstDate(TEXT("2027-02-30"), Day));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatStoreCatalogTest, "Bharat.LiveOps.StoreCatalog", BharatLiveOpsTestFlags)
bool FBharatStoreCatalogTest::RunTest(const FString&)
{
	const TSharedPtr<FJsonObject> Payload = BharatBackendJson::ParseObject(TEXT(R"({
		"packs":[{"sku":"gold_pack_10","price_inr":10,"gold":12,"first_purchase_bonus":12}],
		"cosmetics":[{"id":"horn_shehnai","kind":"horn","name":"Shehnai horn","gold":80,"collection":"diwali","owned":true}],
		"vip":{"tiers":[{"sku":"vip_basic_monthly","price_inr":99}],"active":null},
		"starter_pack_offer":{"sku":"starter_pack","price_inr":49,"contents":{"gold":100}}})"));
	if (!TestTrue(TEXT("valid json"), Payload.IsValid()))
	{
		return false;
	}
	TArray<FBharatStoreOffer> Packs;
	TArray<FBharatStoreOffer> Cosmetics;
	TArray<FBharatStoreOffer> Vip;
	FBharatStoreOffer Starter;
	bool bStarter = false;
	FString ActiveVip;
	TestTrue(TEXT("parses"), UBharatStoreSubsystem::ParseCatalog(*Payload, Packs, Cosmetics, Vip, Starter, bStarter, ActiveVip));
	TestTrue(TEXT("first purchase bonus is shown"), Packs.Num() == 1 && Packs[0].GoldAmount == 24 && Packs[0].PriceInr == 10);
	TestTrue(TEXT("cosmetic price is Gold"), Cosmetics.Num() == 1 && Cosmetics[0].PriceGold == 80 && Cosmetics[0].GoldAmount == 0 && Cosmetics[0].bOwned);
	TestTrue(TEXT("vip"), Vip.Num() == 1 && ActiveVip.IsEmpty());
	TestTrue(TEXT("starter pack"), bStarter && Starter.GoldAmount == 100);

	FBharatPassStatus Pass;
	const TSharedPtr<FJsonObject> PassJson = BharatBackendJson::ParseObject(TEXT(R"({"season":2,"xp":3500,"tier":3,"xp_per_tier":1000,"tiers":50,"premium":true,"claimed":[{"tier":1,"track":"free"},{"tier":2,"track":"premium"}]})"));
	TestTrue(TEXT("pass"), UBharatStoreSubsystem::ParsePass(*PassJson, Pass) && Pass.ReachedTier == 3 && Pass.ClaimedFree.Contains(1) && Pass.ClaimedPremium.Contains(2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatPlaySkusTest, "Bharat.LiveOps.EverySkuIsPriced", BharatLiveOpsTestFlags)

bool FBharatPlaySkusTest::RunTest(const FString&)
{
	FBharatStoreOffer Pack;
	Pack.Id = TEXT("gold_pack_1");
	FBharatStoreOffer Vip;
	Vip.Id = TEXT("vip_month");
	const TArray<FString> Skus = UBharatStoreSubsystem::CollectSkus({ Pack, Pack }, { Vip }, TEXT("starter_pack"), FString());
	TestEqual(TEXT("no repeats and no empty id"), Skus.Num(), 3);
	TestTrue(TEXT("starter pack included"), Skus.Contains(TEXT("starter_pack")));
	return true;
}

#endif
