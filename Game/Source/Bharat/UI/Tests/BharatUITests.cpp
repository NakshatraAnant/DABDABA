// Tests for the interface: every screen builds, the palette is exact, text stays readable, and the maths behind it.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatBackendTypes.h"
#include "Blueprint/UserWidget.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Jobs/BharatJobTypes.h"
#include "Phone/BharatPhoneTypes.h"
#include "UI/Apps/BharatHealthApps.h"
#include "UI/Apps/BharatHistoryApp.h"
#include "UI/Apps/BharatMapApp.h"
#include "UI/Apps/BharatMoneyApps.h"
#include "UI/Apps/BharatSettingsApp.h"
#include "UI/Apps/BharatSocialApps.h"
#include "UI/Apps/BharatStoreApp.h"
#include "UI/Apps/BharatWorkApps.h"
#include "UI/BharatActionScreens.h"
#include "UI/BharatCreatorScreen.h"
#include "UI/BharatFrontScreens.h"
#include "UI/BharatHistoryMissionScreen.h"
#include "UI/BharatHud.h"
#include "UI/BharatMapSubsystem.h"
#include "UI/BharatPhoneHome.h"
#include "UI/BharatSafetyScreens.h"
#include "UI/BharatUIManager.h"
#include "UI/BharatUIStyle.h"
#include "UI/BharatVehicleScreens.h"
#include "UObject/UObjectIterator.h"

namespace BharatUITests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** An empty world: no player, no server, no subsystems of a running game. Every screen must cope with it. */
	struct FEmptyWorld
	{
		FEmptyWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
		}
		~FEmptyWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		UWorld* World = nullptr;
	};

	TSharedPtr<FJsonObject> Json(const TCHAR* Text)
	{
		return BharatBackendJson::ParseObject(Text);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatUIScreensTest, "Bharat.UI.EveryScreenBuilds", BharatUITests::Flags)
bool FBharatUIScreensTest::RunTest(const FString&)
{
	BharatUITests::FEmptyWorld Empty;
	int32 Built = 0;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (!It->IsChildOf(UBharatScreen::StaticClass()) || It->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists) || *It == UBharatScreen::StaticClass())
		{
			continue;
		}
		UUserWidget* Screen = CreateWidget<UUserWidget>(Empty.World, *It);
		if (TestNotNull(*It->GetName(), Screen))
		{
			TestTrue(*(It->GetName() + TEXT(" draws")), Screen->TakeWidget()->GetChildren() != nullptr);
			Screen->ReleaseSlateResources(true);
			++Built;
		}
	}
	TestTrue(TEXT("found the screens"), Built >= 30);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatUIPaletteTest, "Bharat.UI.Palette", BharatUITests::Flags)
bool FBharatUIPaletteTest::RunTest(const FString&)
{
	const TPair<EBharatUIColour, const TCHAR*> Expected[] = {
		{ EBharatUIColour::Ink, TEXT("14161C") }, { EBharatUIColour::Paper, TEXT("F4EFE6") }, { EBharatUIColour::Saffron, TEXT("F2A33A") },
		{ EBharatUIColour::Teal, TEXT("2BB5A8") }, { EBharatUIColour::Siren, TEXT("E5484D") }, { EBharatUIColour::PoliceBlue, TEXT("4F8DF7") }, { EBharatUIColour::Gold, TEXT("E8C547") } };
	for (const TPair<EBharatUIColour, const TCHAR*>& Each : Expected)
	{
		TestEqual(Each.Value, UBharatUIStyle::BaseColour(Each.Key).ToHex().Left(6), FString(Each.Value));
		TestTrue(TEXT("no mode leaves the palette alone"), UBharatUIStyle::ColourFor(Each.Key, EBharatColourBlindMode::Off).Equals(FLinearColor(UBharatUIStyle::BaseColour(Each.Key)), 0.01f));
	}
	for (const EBharatColourBlindMode Mode : { EBharatColourBlindMode::Protanopia, EBharatColourBlindMode::Deuteranopia, EBharatColourBlindMode::Tritanopia })
	{
		TestFalse(TEXT("good and danger stay apart"), UBharatUIStyle::ColourFor(EBharatUIColour::Teal, Mode).Equals(UBharatUIStyle::ColourFor(EBharatUIColour::Siren, Mode), 0.1f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatUITextTest, "Bharat.UI.TextSizes", BharatUITests::Flags)
bool FBharatUITextTest::RunTest(const FString&)
{
	const float Scales[] = { 1.f, 1.25f, 1.5f };
	const float Before = UBharatUIStyle::GetTextScale();
	for (int32 Step = 0; Step < 3; ++Step)
	{
		UBharatUIStyle::SetTextScaleStep(Step);
		TestEqual(TEXT("scale"), UBharatUIStyle::GetTextScale(), Scales[Step]);
		TestTrue(TEXT("body never below 14"), UBharatUIStyle::Body(8.f).Size >= UBharatUIStyle::MinBody * 0.75f * Scales[Step] - 0.51f);
		TestTrue(TEXT("label never below 12"), UBharatUIStyle::Label(6.f).Size >= UBharatUIStyle::MinLabel * 0.75f * Scales[Step] - 0.51f);
	}
	UBharatUIStyle::SetTextScaleStep(Before > 1.4f ? 2 : Before > 1.1f ? 1 : 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatUILanguageTest, "Bharat.UI.Strings", BharatUITests::Flags)
bool FBharatUILanguageTest::RunTest(const FString&)
{
	TestEqual(TEXT("lakh"), BharatText::GroupDigits(100000), FString(TEXT("1,00,000")));
	TestEqual(TEXT("crore"), BharatText::GroupDigits(12345678), FString(TEXT("1,23,45,678")));
	TestEqual(TEXT("small"), BharatText::GroupDigits(999), FString(TEXT("999")));
	TestEqual(TEXT("negative"), BharatText::GroupDigits(-1500), FString(TEXT("-1,500")));
	TMap<FString, FString> Rows;
	TestTrue(TEXT("csv"), BharatText::ParseCsv(TEXT("Key,SourceString\n\"A.B\",\"One, \"\"two\"\"\"\n\"C\",\"Three\"\n"), Rows));
	TestEqual(TEXT("quotes"), Rows.FindRef(TEXT("A.B")), FString(TEXT("One, \"two\"")));
	TestEqual(TEXT("plain"), Rows.FindRef(TEXT("C")), FString(TEXT("Three")));

	const FString Before = BharatText::GetLanguage();
	for (const FString& Language : BharatText::Languages())
	{
		BharatText::SetLanguage(Language);
		TestTrue(TEXT("map credit names OpenStreetMap"), BharatText::MapCredit().ToString().Contains(TEXT("OpenStreetMap")));
		for (const UBharatPhoneHome::FTile& Tile : UBharatPhoneHome::Tiles())
		{
			TestTrue(*Tile.App.ToString(), BharatText::Has(TEXT("Phone.App.") + Tile.App.ToString()));
		}
		for (const TCHAR* Reason : { TEXT("garage_full"), TEXT("cooldown"), TEXT("insufficient_funds"), TEXT("billing_unavailable") })
		{
			TestNotEqual(Reason, BharatText::Reason(Reason).ToString(), BharatText::Reason(TEXT("internal")).ToString());
		}
	}
	BharatText::SetLanguage(Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatUIStageTest, "Bharat.UI.FirstScreens", BharatUITests::Flags)
bool FBharatUIStageTest::RunTest(const FString&)
{
	auto Stage = [](EBharatLoginState State, bool bCode) { return UBharatUIManager::ChooseStage(true, false, static_cast<uint8>(State), bCode); };
	TestEqual(TEXT("age comes first"), Stage(EBharatLoginState::NeedsAgeGate, true), EBharatUIStage::AgeGate);
	TestEqual(TEXT("then consent"), Stage(EBharatLoginState::NeedsConsent, true), EBharatUIStage::Consent);
	TestEqual(TEXT("then the code"), Stage(EBharatLoginState::Ready, false), EBharatUIStage::RoleplayCode);
	TestEqual(TEXT("then the title"), Stage(EBharatLoginState::Ready, true), EBharatUIStage::Title);
	TestEqual(TEXT("loading until there is a character"), UBharatUIManager::ChooseStage(false, false, 0, true), EBharatUIStage::Loading);
	TestEqual(TEXT("game"), UBharatUIManager::ChooseStage(false, true, 0, true), EBharatUIStage::Game);
	for (const FName App : BharatPhoneApps::All())
	{
		TestTrue(*App.ToString(), UBharatUIManager::GetAppClass(App) != nullptr);
		TestTrue(TEXT("on the home screen"), UBharatPhoneHome::Tiles().ContainsByPredicate([App](const UBharatPhoneHome::FTile& Tile) { return Tile.App == App; }));
	}
	int32 Year = 0;
	TestTrue(TEXT("good year"), UBharatAgeGateScreen::IsPlausibleYear(TEXT("2001"), 2026, Year) && Year == 2001);
	TestFalse(TEXT("short year"), UBharatAgeGateScreen::IsPlausibleYear(TEXT("201"), 2026, Year));
	TestFalse(TEXT("future year"), UBharatAgeGateScreen::IsPlausibleYear(TEXT("2027"), 2026, Year));
	TestEqual(TEXT("first free place"), UBharatCreatorScreen::FirstFreeSlot({ 1, 3 }, 3), 2);
	TestEqual(TEXT("no free place"), UBharatCreatorScreen::FirstFreeSlot({ 1, 2, 3 }, 3), static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatUIControlsTest, "Bharat.UI.Controls", BharatUITests::Flags)
bool FBharatUIControlsTest::RunTest(const FString&)
{
	TestTrue(TEXT("dead zone"), FBharatStick::Read(FVector2f::ZeroVector, FVector2f(3.f, 0.f)).IsZero());
	const FVector2D Up = FBharatStick::Read(FVector2f::ZeroVector, FVector2f(0.f, -200.f));
	TestTrue(TEXT("up is forward and never over one"), Up.Y > 0.99 && Up.Y <= 1.001 && FMath::IsNearlyZero(Up.X));

	FBharatClientPrefs Prefs;
	Prefs.ControlScale = 0.8f;
	for (const FBharatHudControl& Control : FBharatHudControl::Layout(true, Prefs))
	{
		TestTrue(*Control.Id.ToString(), Control.Size >= UBharatUIStyle::MinTouch);
	}
	const TArray<FBharatHudControl> Right = FBharatHudControl::Layout(false, FBharatClientPrefs());
	Prefs = FBharatClientPrefs();
	Prefs.bLeftHanded = true;
	const TArray<FBharatHudControl> Left = FBharatHudControl::Layout(false, Prefs);
	TestTrue(TEXT("left-handed is mirrored"), Right.Num() > 0 && Left.Num() == Right.Num() && FMath::IsNearlyEqual(Left[0].Centre.X, -Right[0].Centre.X));

	Prefs = FBharatClientPrefs();
	UBharatSettingsApp::SwapControls(Prefs, true, TEXT("horn"), TEXT("brake"));
	TArray<FName> Ids;
	for (const FBharatHudControl& Control : FBharatHudControl::Layout(true, Prefs))
	{
		TestFalse(TEXT("no action twice"), Ids.Contains(Control.Id));
		Ids.Add(Control.Id);
	}
	TestEqual(TEXT("horn's place brakes"), Prefs.ControlSwaps.FindRef(TEXT("horn")), FName(TEXT("brake")));
	TestEqual(TEXT("brake's place sounds the horn"), Prefs.ControlSwaps.FindRef(TEXT("brake")), FName(TEXT("horn")));
	TestTrue(TEXT("pin"), UBharatSettingsApp::IsPin(TEXT("1234")) && UBharatSettingsApp::IsPin(TEXT("123456")));
	TestFalse(TEXT("not a pin"), UBharatSettingsApp::IsPin(TEXT("123")) || UBharatSettingsApp::IsPin(TEXT("12a4")) || UBharatSettingsApp::IsPin(TEXT("1234567")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatUIMapTest, "Bharat.UI.Map", BharatUITests::Flags)
bool FBharatUIMapTest::RunTest(const FString&)
{
	FBharatMapView View;
	View.CentreCm = FVector2D(1000.0, -2000.0);
	View.CmPerUnit = 250.f;
	const FVector2f Size(600.f, 360.f);
	const FVector2D Spot(5000.0, 4000.0);
	TestTrue(TEXT("there and back"), View.ToWorld(View.ToLocal(Spot, Size), Size).Equals(Spot, 1.0));
	TestTrue(TEXT("north is up"), View.ToLocal(View.CentreCm + FVector2D(0.0, -1000.0), Size).Y < Size.Y * 0.5f);

	FBharatMapRoad First;
	First.Points = { FVector2f(0.f, 0.f), FVector2f(10000.f, 0.f) };
	FBharatMapRoad Second;
	Second.Points = { FVector2f(10000.f, 0.f), FVector2f(10000.f, 10000.f) };
	const TArray<FVector2f> Route = UBharatMapSubsystem::FindRoute({ First, Second }, FVector2f(0.f, 100.f), FVector2f(10000.f, 9900.f));
	TestTrue(TEXT("route turns the corner"), Route.ContainsByPredicate([](const FVector2f& Each) { return (Each - FVector2f(10000.f, 0.f)).Size() < 100.f; }));

	FVector2f A(-100.f, 0.f);
	FVector2f B(100.f, 0.f);
	TestTrue(TEXT("crosses the circle"), UBharatMapSubsystem::ClipToCircle(A, B, FVector2f::ZeroVector, 50.f));
	TestTrue(TEXT("cut to the circle"), FMath::IsNearlyEqual(FMath::Abs(A.X), 50.f, 0.5f) && FMath::IsNearlyEqual(FMath::Abs(B.X), 50.f, 0.5f));
	FVector2f C(-100.f, 80.f);
	FVector2f D(100.f, 80.f);
	TestFalse(TEXT("misses the circle"), UBharatMapSubsystem::ClipToCircle(C, D, FVector2f::ZeroVector, 50.f));

	// Every marker has its own shape, so colour is never the only sign.
	TSet<EBharatShape> Shapes;
	for (const EBharatMapMarker Kind : { EBharatMapMarker::Job, EBharatMapMarker::Shop, EBharatMapMarker::Police, EBharatMapMarker::GangTurf, EBharatMapMarker::SafeZone, EBharatMapMarker::Heritage })
	{
		Shapes.Add(UBharatMapSubsystem::ShapeFor(Kind));
	}
	TestEqual(TEXT("six shapes"), Shapes.Num(), 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatUIHistoryTest, "Bharat.UI.HistoryCooldown", BharatUITests::Flags)
bool FBharatUIHistoryTest::RunTest(const FString&)
{
	TestEqual(TEXT("nothing earlier"), FBharatHistoryStarts::SecondsToWait({}, 1000.0), 0);
	TestEqual(TEXT("a start 20 s ago"), FBharatHistoryStarts::SecondsToWait({ 980.0 }, 1000.0), 40);
	TestEqual(TEXT("a start 2 min ago"), FBharatHistoryStarts::SecondsToWait({ 880.0 }, 1000.0), 0);
	TestEqual(TEXT("five in the hour"), FBharatHistoryStarts::SecondsToWait({ 4000.0, 4200.0, 4400.0, 4600.0, 4800.0 }, 5000.0), 2600);

	const FText Plain = FText::FromString(TEXT("as given"));
	FBharatHistoryStarts::Reset();
	FBharatHistoryStarts::Note(100.0);
	TestEqual(TEXT("first failure keeps its words"), FBharatHistoryStarts::Explain(Plain, 101.0).ToString(), Plain.ToString());
	FBharatHistoryStarts::Reset();
	FBharatHistoryStarts::Note(100.0);
	FBharatHistoryStarts::Note(130.0);
	TestEqual(TEXT("a quick second start is explained"), FBharatHistoryStarts::Explain(Plain, 131.0).ToString(), BharatText::Get(TEXT("History.CooldownMinute")).ToString());
	FBharatHistoryStarts::Reset();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatUIActionsTest, "Bharat.UI.ActionsOffered", BharatUITests::Flags)
bool FBharatUIActionsTest::RunTest(const FString&)
{
	FBharatPersonFacts Facts;
	TestTrue(TEXT("report and block are always there"), Facts.Actions().Contains(TEXT("report")) && Facts.Actions().Contains(TEXT("block")));
	TestFalse(TEXT("only police cuff"), Facts.Actions().Contains(TEXT("cuff")));
	Facts.bOfficerOnDuty = true;
	TestTrue(TEXT("an officer may cuff"), Facts.Actions().Contains(TEXT("cuff")));
	TestFalse(TEXT("frisk needs cuffs"), Facts.Actions().Contains(TEXT("frisk")));
	Facts.bTargetCuffed = true;
	TestTrue(TEXT("frisk and book once cuffed"), Facts.Actions().Contains(TEXT("frisk")) && Facts.Actions().Contains(TEXT("book")));

	FName Heist;
	FString Leader;
	TestTrue(TEXT("invite"), UBharatHeistScreen::ParseInvite(TEXT("bank_job|Meera Joshi"), Heist, Leader) && Heist == TEXT("bank_job") && Leader == TEXT("Meera Joshi"));
	TestFalse(TEXT("no heist"), UBharatHeistScreen::ParseInvite(TEXT("|Meera"), Heist, Leader));

	TestTrue(TEXT("idle driver asks for a fare"), UBharatJobsApp::ActionsFor(BharatJobIds::AutoDriver, EBharatJobStage::Idle, false) == TArray<EBharatJobAction>{ EBharatJobAction::RequestTask });
	TestTrue(TEXT("meter or bargain"), UBharatJobsApp::ActionsFor(BharatJobIds::AutoDriver, EBharatJobStage::Offer, false).Contains(EBharatJobAction::AcceptBargain));
	TestTrue(TEXT("vendor needs a cart"), UBharatJobsApp::ActionsFor(BharatJobIds::Vendor, EBharatJobStage::Selling, false) == TArray<EBharatJobAction>{ EBharatJobAction::PlaceCart });
	TestTrue(TEXT("level is named"), UBharatJobsApp::ExplainLock(TEXT("level_8"), 8).ToString().Contains(TEXT("8")));
	TestEqual(TEXT("suspended"), UBharatJobsApp::ExplainLock(TEXT("licence_suspended"), 0).ToString(), BharatText::Get(TEXT("Jobs.Block.licence_suspended")).ToString());

	FString UserId;
	FString Name;
	UBharatReportScreen::ParseTarget(TEXT("u-1|Arjun"), UserId, Name);
	TestTrue(TEXT("report target"), UserId == TEXT("u-1") && Name == TEXT("Arjun"));
	TestEqual(TEXT("five pages of emotes"), UBharatEmoteWheel::PageCount(40), 5);
	TestEqual(TEXT("one page when empty"), UBharatEmoteWheel::PageCount(0), 1);
	TestTrue(TEXT("first emote is on top"), UBharatEmoteWheel::SlotOffset(0, 100.0).Equals(FVector2D(0.0, -100.0), 0.1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatUIMoneyTest, "Bharat.UI.MoneyAndPapers", BharatUITests::Flags)
bool FBharatUIMoneyTest::RunTest(const FString&)
{
	const TSharedPtr<FJsonObject> Reply = BharatUITests::Json(TEXT(R"({"challans":[{"id":"a","offence_id":"no_helmet","amount":1000,"paid_ms":null},{"id":"b","offence_id":"overspeed","amount":2000,"paid_ms":1700000000000},{"id":"c","offence_id":"no_puc","amount":500,"overdue":true}]})"));
	if (!TestTrue(TEXT("json"), Reply.IsValid()))
	{
		return false;
	}
	TArray<FBharatChallan> Challans;
	FBharatChallan::Parse(*Reply, Challans);
	int64 Total = 0;
	const TArray<FString> Ids = FBharatChallan::Payable(Challans, Total);
	TestTrue(TEXT("only the unpaid ones"), Ids == TArray<FString>{ TEXT("a"), TEXT("c") });
	TestEqual(TEXT("their total"), Total, static_cast<int64>(1500));
	TArray<FBharatChallan> Many;
	Many.SetNum(60);
	TestEqual(TEXT("fifty in one call"), FBharatChallan::Payable(Many, Total).Num(), 50);

	TestEqual(TEXT("fuel that fits"), UBharatFuelScreen::UnitsThatFit(3.2, 10.0), 6);
	TestEqual(TEXT("full tank"), UBharatFuelScreen::UnitsThatFit(10.0, 10.0), 0);

	const TSharedPtr<FJsonObject> Inventory = BharatUITests::Json(TEXT(R"({"garage_slots":3,"vehicles":[{"id":"v1","vehicle_row":"scooter_110","plate":"MH 01 AB 1234"}]})"));
	TArray<FBharatOwnedVehicle> Vehicles;
	int32 Slots = 0;
	FBharatOwnedVehicle::Parse(*Inventory, Vehicles, Slots);
	TestTrue(TEXT("garage"), Slots == 3 && Vehicles.Num() == 1 && Vehicles[0].Row == TEXT("scooter_110"));

	FBharatStoreOffer Offer;
	Offer.Kind = TEXT("emote");
	Offer.Collection = TEXT("holi");
	TestTrue(TEXT("store tabs"), UBharatStoreApp::Shows(FString(), Offer) && UBharatStoreApp::Shows(TEXT("holi"), Offer) && UBharatStoreApp::Shows(TEXT("emote"), Offer) && !UBharatStoreApp::Shows(TEXT("outfit"), Offer));

	EBharatClothingSlot Worn = EBharatClothingSlot::Top;
	TestTrue(TEXT("outerwear"), UBharatWardrobeApp::SlotFromId(TEXT("Outerwear"), Worn) && Worn == EBharatClothingSlot::Outerwear);
	TestFalse(TEXT("unknown place"), UBharatWardrobeApp::SlotFromId(TEXT("tail"), Worn));
	TestTrue(TEXT("period clothes"), UBharatWardrobeApp::IsPeriodItem(TEXT("cos_period_1942_coat")));
	TestEqual(TEXT("photo name"), UBharatCameraApp::PhotoName(FDateTime(2026, 12, 19, 18, 5, 9)), FString(TEXT("Bharat_20261219_180509.png")));
	return true;
}

#endif
