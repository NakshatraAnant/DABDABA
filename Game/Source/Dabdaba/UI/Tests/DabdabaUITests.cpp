// Tests for the interface: every screen builds, the palette is exact, text stays readable, and the maths behind it.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaBackendTypes.h"
#include "Blueprint/UserWidget.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Jobs/DabdabaJobTypes.h"
#include "Phone/DabdabaPhoneTypes.h"
#include "UI/Apps/DabdabaHealthApps.h"
#include "UI/Apps/DabdabaHistoryApp.h"
#include "UI/Apps/DabdabaMapApp.h"
#include "UI/Apps/DabdabaMoneyApps.h"
#include "UI/Apps/DabdabaSettingsApp.h"
#include "UI/Apps/DabdabaSocialApps.h"
#include "UI/Apps/DabdabaStoreApp.h"
#include "UI/Apps/DabdabaWorkApps.h"
#include "UI/DabdabaActionScreens.h"
#include "UI/DabdabaCreatorScreen.h"
#include "UI/DabdabaFrontScreens.h"
#include "UI/DabdabaHistoryMissionScreen.h"
#include "UI/DabdabaHud.h"
#include "UI/DabdabaMapSubsystem.h"
#include "UI/DabdabaPhoneHome.h"
#include "UI/DabdabaSafetyScreens.h"
#include "UI/DabdabaUIManager.h"
#include "UI/DabdabaUIStyle.h"
#include "UI/DabdabaVehicleScreens.h"
#include "UObject/UObjectIterator.h"

namespace DabdabaUITests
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
		return DabdabaBackendJson::ParseObject(Text);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaUIScreensTest, "Dabdaba.UI.EveryScreenBuilds", DabdabaUITests::Flags)
bool FDabdabaUIScreensTest::RunTest(const FString&)
{
	DabdabaUITests::FEmptyWorld Empty;
	int32 Built = 0;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		if (!It->IsChildOf(UDabdabaScreen::StaticClass()) || It->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists) || *It == UDabdabaScreen::StaticClass())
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaUIPaletteTest, "Dabdaba.UI.Palette", DabdabaUITests::Flags)
bool FDabdabaUIPaletteTest::RunTest(const FString&)
{
	const TPair<EDabdabaUIColour, const TCHAR*> Expected[] = {
		{ EDabdabaUIColour::Ink, TEXT("14161C") }, { EDabdabaUIColour::Paper, TEXT("F4EFE6") }, { EDabdabaUIColour::Saffron, TEXT("F2A33A") },
		{ EDabdabaUIColour::Teal, TEXT("2BB5A8") }, { EDabdabaUIColour::Siren, TEXT("E5484D") }, { EDabdabaUIColour::PoliceBlue, TEXT("4F8DF7") }, { EDabdabaUIColour::Gold, TEXT("E8C547") } };
	for (const TPair<EDabdabaUIColour, const TCHAR*>& Each : Expected)
	{
		TestEqual(Each.Value, UDabdabaUIStyle::BaseColour(Each.Key).ToHex().Left(6), FString(Each.Value));
		TestTrue(TEXT("no mode leaves the palette alone"), UDabdabaUIStyle::ColourFor(Each.Key, EDabdabaColourBlindMode::Off).Equals(FLinearColor(UDabdabaUIStyle::BaseColour(Each.Key)), 0.01f));
	}
	for (const EDabdabaColourBlindMode Mode : { EDabdabaColourBlindMode::Protanopia, EDabdabaColourBlindMode::Deuteranopia, EDabdabaColourBlindMode::Tritanopia })
	{
		TestFalse(TEXT("good and danger stay apart"), UDabdabaUIStyle::ColourFor(EDabdabaUIColour::Teal, Mode).Equals(UDabdabaUIStyle::ColourFor(EDabdabaUIColour::Siren, Mode), 0.1f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaUITextTest, "Dabdaba.UI.TextSizes", DabdabaUITests::Flags)
bool FDabdabaUITextTest::RunTest(const FString&)
{
	const float Scales[] = { 1.f, 1.25f, 1.5f };
	const float Before = UDabdabaUIStyle::GetTextScale();
	for (int32 Step = 0; Step < 3; ++Step)
	{
		UDabdabaUIStyle::SetTextScaleStep(Step);
		TestEqual(TEXT("scale"), UDabdabaUIStyle::GetTextScale(), Scales[Step]);
		TestTrue(TEXT("body never below 14"), UDabdabaUIStyle::Body(8.f).Size >= UDabdabaUIStyle::MinBody * 0.75f * Scales[Step] - 0.51f);
		TestTrue(TEXT("label never below 12"), UDabdabaUIStyle::Label(6.f).Size >= UDabdabaUIStyle::MinLabel * 0.75f * Scales[Step] - 0.51f);
	}
	UDabdabaUIStyle::SetTextScaleStep(Before > 1.4f ? 2 : Before > 1.1f ? 1 : 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaUILanguageTest, "Dabdaba.UI.Strings", DabdabaUITests::Flags)
bool FDabdabaUILanguageTest::RunTest(const FString&)
{
	TestEqual(TEXT("lakh"), DabdabaText::GroupDigits(100000), FString(TEXT("1,00,000")));
	TestEqual(TEXT("crore"), DabdabaText::GroupDigits(12345678), FString(TEXT("1,23,45,678")));
	TestEqual(TEXT("small"), DabdabaText::GroupDigits(999), FString(TEXT("999")));
	TestEqual(TEXT("negative"), DabdabaText::GroupDigits(-1500), FString(TEXT("-1,500")));
	TMap<FString, FString> Rows;
	TestTrue(TEXT("csv"), DabdabaText::ParseCsv(TEXT("Key,SourceString\n\"A.B\",\"One, \"\"two\"\"\"\n\"C\",\"Three\"\n"), Rows));
	TestEqual(TEXT("quotes"), Rows.FindRef(TEXT("A.B")), FString(TEXT("One, \"two\"")));
	TestEqual(TEXT("plain"), Rows.FindRef(TEXT("C")), FString(TEXT("Three")));

	const FString Before = DabdabaText::GetLanguage();
	for (const FString& Language : DabdabaText::Languages())
	{
		DabdabaText::SetLanguage(Language);
		TestTrue(TEXT("map credit names OpenStreetMap"), DabdabaText::MapCredit().ToString().Contains(TEXT("OpenStreetMap")));
		for (const UDabdabaPhoneHome::FTile& Tile : UDabdabaPhoneHome::Tiles())
		{
			TestTrue(*Tile.App.ToString(), DabdabaText::Has(TEXT("Phone.App.") + Tile.App.ToString()));
		}
		for (const TCHAR* Reason : { TEXT("garage_full"), TEXT("cooldown"), TEXT("insufficient_funds"), TEXT("billing_unavailable") })
		{
			TestNotEqual(Reason, DabdabaText::Reason(Reason).ToString(), DabdabaText::Reason(TEXT("internal")).ToString());
		}
	}
	DabdabaText::SetLanguage(Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaUIStageTest, "Dabdaba.UI.FirstScreens", DabdabaUITests::Flags)
bool FDabdabaUIStageTest::RunTest(const FString&)
{
	auto Stage = [](EDabdabaLoginState State, bool bCode) { return UDabdabaUIManager::ChooseStage(true, false, static_cast<uint8>(State), bCode); };
	TestEqual(TEXT("age comes first"), Stage(EDabdabaLoginState::NeedsAgeGate, true), EDabdabaUIStage::AgeGate);
	TestEqual(TEXT("then consent"), Stage(EDabdabaLoginState::NeedsConsent, true), EDabdabaUIStage::Consent);
	TestEqual(TEXT("then the code"), Stage(EDabdabaLoginState::Ready, false), EDabdabaUIStage::RoleplayCode);
	TestEqual(TEXT("then the title"), Stage(EDabdabaLoginState::Ready, true), EDabdabaUIStage::Title);
	TestEqual(TEXT("loading until there is a character"), UDabdabaUIManager::ChooseStage(false, false, 0, true), EDabdabaUIStage::Loading);
	TestEqual(TEXT("game"), UDabdabaUIManager::ChooseStage(false, true, 0, true), EDabdabaUIStage::Game);
	for (const FName App : DabdabaPhoneApps::All())
	{
		TestTrue(*App.ToString(), UDabdabaUIManager::GetAppClass(App) != nullptr);
		TestTrue(TEXT("on the home screen"), UDabdabaPhoneHome::Tiles().ContainsByPredicate([App](const UDabdabaPhoneHome::FTile& Tile) { return Tile.App == App; }));
	}
	int32 Year = 0;
	TestTrue(TEXT("good year"), UDabdabaAgeGateScreen::IsPlausibleYear(TEXT("2001"), 2026, Year) && Year == 2001);
	TestFalse(TEXT("short year"), UDabdabaAgeGateScreen::IsPlausibleYear(TEXT("201"), 2026, Year));
	TestFalse(TEXT("future year"), UDabdabaAgeGateScreen::IsPlausibleYear(TEXT("2027"), 2026, Year));
	TestEqual(TEXT("first free place"), UDabdabaCreatorScreen::FirstFreeSlot({ 1, 3 }, 3), 2);
	TestEqual(TEXT("no free place"), UDabdabaCreatorScreen::FirstFreeSlot({ 1, 2, 3 }, 3), static_cast<int32>(INDEX_NONE));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaUIControlsTest, "Dabdaba.UI.Controls", DabdabaUITests::Flags)
bool FDabdabaUIControlsTest::RunTest(const FString&)
{
	TestTrue(TEXT("dead zone"), FDabdabaStick::Read(FVector2f::ZeroVector, FVector2f(3.f, 0.f)).IsZero());
	const FVector2D Up = FDabdabaStick::Read(FVector2f::ZeroVector, FVector2f(0.f, -200.f));
	TestTrue(TEXT("up is forward and never over one"), Up.Y > 0.99 && Up.Y <= 1.001 && FMath::IsNearlyZero(Up.X));

	FDabdabaClientPrefs Prefs;
	Prefs.ControlScale = 0.8f;
	for (const FDabdabaHudControl& Control : FDabdabaHudControl::Layout(true, Prefs))
	{
		TestTrue(*Control.Id.ToString(), Control.Size >= UDabdabaUIStyle::MinTouch);
	}
	const TArray<FDabdabaHudControl> Right = FDabdabaHudControl::Layout(false, FDabdabaClientPrefs());
	Prefs = FDabdabaClientPrefs();
	Prefs.bLeftHanded = true;
	const TArray<FDabdabaHudControl> Left = FDabdabaHudControl::Layout(false, Prefs);
	TestTrue(TEXT("left-handed is mirrored"), Right.Num() > 0 && Left.Num() == Right.Num() && FMath::IsNearlyEqual(Left[0].Centre.X, -Right[0].Centre.X));

	Prefs = FDabdabaClientPrefs();
	UDabdabaSettingsApp::SwapControls(Prefs, true, TEXT("horn"), TEXT("brake"));
	TArray<FName> Ids;
	for (const FDabdabaHudControl& Control : FDabdabaHudControl::Layout(true, Prefs))
	{
		TestFalse(TEXT("no action twice"), Ids.Contains(Control.Id));
		Ids.Add(Control.Id);
	}
	TestEqual(TEXT("horn's place brakes"), Prefs.ControlSwaps.FindRef(TEXT("horn")), FName(TEXT("brake")));
	TestEqual(TEXT("brake's place sounds the horn"), Prefs.ControlSwaps.FindRef(TEXT("brake")), FName(TEXT("horn")));
	TestTrue(TEXT("pin"), UDabdabaSettingsApp::IsPin(TEXT("1234")) && UDabdabaSettingsApp::IsPin(TEXT("123456")));
	TestFalse(TEXT("not a pin"), UDabdabaSettingsApp::IsPin(TEXT("123")) || UDabdabaSettingsApp::IsPin(TEXT("12a4")) || UDabdabaSettingsApp::IsPin(TEXT("1234567")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaUIMapTest, "Dabdaba.UI.Map", DabdabaUITests::Flags)
bool FDabdabaUIMapTest::RunTest(const FString&)
{
	FDabdabaMapView View;
	View.CentreCm = FVector2D(1000.0, -2000.0);
	View.CmPerUnit = 250.f;
	const FVector2f Size(600.f, 360.f);
	const FVector2D Spot(5000.0, 4000.0);
	TestTrue(TEXT("there and back"), View.ToWorld(View.ToLocal(Spot, Size), Size).Equals(Spot, 1.0));
	TestTrue(TEXT("north is up"), View.ToLocal(View.CentreCm + FVector2D(0.0, -1000.0), Size).Y < Size.Y * 0.5f);

	FDabdabaMapRoad First;
	First.Points = { FVector2f(0.f, 0.f), FVector2f(10000.f, 0.f) };
	FDabdabaMapRoad Second;
	Second.Points = { FVector2f(10000.f, 0.f), FVector2f(10000.f, 10000.f) };
	const TArray<FVector2f> Route = UDabdabaMapSubsystem::FindRoute({ First, Second }, FVector2f(0.f, 100.f), FVector2f(10000.f, 9900.f));
	TestTrue(TEXT("route turns the corner"), Route.ContainsByPredicate([](const FVector2f& Each) { return (Each - FVector2f(10000.f, 0.f)).Size() < 100.f; }));

	FVector2f A(-100.f, 0.f);
	FVector2f B(100.f, 0.f);
	TestTrue(TEXT("crosses the circle"), UDabdabaMapSubsystem::ClipToCircle(A, B, FVector2f::ZeroVector, 50.f));
	TestTrue(TEXT("cut to the circle"), FMath::IsNearlyEqual(FMath::Abs(A.X), 50.f, 0.5f) && FMath::IsNearlyEqual(FMath::Abs(B.X), 50.f, 0.5f));
	FVector2f C(-100.f, 80.f);
	FVector2f D(100.f, 80.f);
	TestFalse(TEXT("misses the circle"), UDabdabaMapSubsystem::ClipToCircle(C, D, FVector2f::ZeroVector, 50.f));

	// Every marker has its own shape, so colour is never the only sign.
	TSet<EDabdabaShape> Shapes;
	for (const EDabdabaMapMarker Kind : { EDabdabaMapMarker::Job, EDabdabaMapMarker::Shop, EDabdabaMapMarker::Police, EDabdabaMapMarker::GangTurf, EDabdabaMapMarker::SafeZone, EDabdabaMapMarker::Heritage })
	{
		Shapes.Add(UDabdabaMapSubsystem::ShapeFor(Kind));
	}
	TestEqual(TEXT("six shapes"), Shapes.Num(), 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaUIHistoryTest, "Dabdaba.UI.HistoryCooldown", DabdabaUITests::Flags)
bool FDabdabaUIHistoryTest::RunTest(const FString&)
{
	TestEqual(TEXT("nothing earlier"), FDabdabaHistoryStarts::SecondsToWait({}, 1000.0), 0);
	TestEqual(TEXT("a start 20 s ago"), FDabdabaHistoryStarts::SecondsToWait({ 980.0 }, 1000.0), 40);
	TestEqual(TEXT("a start 2 min ago"), FDabdabaHistoryStarts::SecondsToWait({ 880.0 }, 1000.0), 0);
	TestEqual(TEXT("five in the hour"), FDabdabaHistoryStarts::SecondsToWait({ 4000.0, 4200.0, 4400.0, 4600.0, 4800.0 }, 5000.0), 2600);

	const FText Plain = FText::FromString(TEXT("as given"));
	FDabdabaHistoryStarts::Reset();
	FDabdabaHistoryStarts::Note(100.0);
	TestEqual(TEXT("first failure keeps its words"), FDabdabaHistoryStarts::Explain(Plain, 101.0).ToString(), Plain.ToString());
	FDabdabaHistoryStarts::Reset();
	FDabdabaHistoryStarts::Note(100.0);
	FDabdabaHistoryStarts::Note(130.0);
	TestEqual(TEXT("a quick second start is explained"), FDabdabaHistoryStarts::Explain(Plain, 131.0).ToString(), DabdabaText::Get(TEXT("History.CooldownMinute")).ToString());
	FDabdabaHistoryStarts::Reset();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaUIActionsTest, "Dabdaba.UI.ActionsOffered", DabdabaUITests::Flags)
bool FDabdabaUIActionsTest::RunTest(const FString&)
{
	FDabdabaPersonFacts Facts;
	TestTrue(TEXT("report and block are always there"), Facts.Actions().Contains(TEXT("report")) && Facts.Actions().Contains(TEXT("block")));
	TestFalse(TEXT("only police cuff"), Facts.Actions().Contains(TEXT("cuff")));
	Facts.bOfficerOnDuty = true;
	TestTrue(TEXT("an officer may cuff"), Facts.Actions().Contains(TEXT("cuff")));
	TestFalse(TEXT("frisk needs cuffs"), Facts.Actions().Contains(TEXT("frisk")));
	Facts.bTargetCuffed = true;
	TestTrue(TEXT("frisk and book once cuffed"), Facts.Actions().Contains(TEXT("frisk")) && Facts.Actions().Contains(TEXT("book")));

	FName Heist;
	FString Leader;
	TestTrue(TEXT("invite"), UDabdabaHeistScreen::ParseInvite(TEXT("bank_job|Meera Joshi"), Heist, Leader) && Heist == TEXT("bank_job") && Leader == TEXT("Meera Joshi"));
	TestFalse(TEXT("no heist"), UDabdabaHeistScreen::ParseInvite(TEXT("|Meera"), Heist, Leader));

	TestTrue(TEXT("idle driver asks for a fare"), UDabdabaJobsApp::ActionsFor(DabdabaJobIds::AutoDriver, EDabdabaJobStage::Idle, false) == TArray<EDabdabaJobAction>{ EDabdabaJobAction::RequestTask });
	TestTrue(TEXT("meter or bargain"), UDabdabaJobsApp::ActionsFor(DabdabaJobIds::AutoDriver, EDabdabaJobStage::Offer, false).Contains(EDabdabaJobAction::AcceptBargain));
	TestTrue(TEXT("vendor needs a cart"), UDabdabaJobsApp::ActionsFor(DabdabaJobIds::Vendor, EDabdabaJobStage::Selling, false) == TArray<EDabdabaJobAction>{ EDabdabaJobAction::PlaceCart });
	TestTrue(TEXT("level is named"), UDabdabaJobsApp::ExplainLock(TEXT("level_8"), 8).ToString().Contains(TEXT("8")));
	TestEqual(TEXT("suspended"), UDabdabaJobsApp::ExplainLock(TEXT("licence_suspended"), 0).ToString(), DabdabaText::Get(TEXT("Jobs.Block.licence_suspended")).ToString());

	FString UserId;
	FString Name;
	UDabdabaReportScreen::ParseTarget(TEXT("u-1|Arjun"), UserId, Name);
	TestTrue(TEXT("report target"), UserId == TEXT("u-1") && Name == TEXT("Arjun"));
	TestEqual(TEXT("five pages of emotes"), UDabdabaEmoteWheel::PageCount(40), 5);
	TestEqual(TEXT("one page when empty"), UDabdabaEmoteWheel::PageCount(0), 1);
	TestTrue(TEXT("first emote is on top"), UDabdabaEmoteWheel::SlotOffset(0, 100.0).Equals(FVector2D(0.0, -100.0), 0.1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaUIMoneyTest, "Dabdaba.UI.MoneyAndPapers", DabdabaUITests::Flags)
bool FDabdabaUIMoneyTest::RunTest(const FString&)
{
	const TSharedPtr<FJsonObject> Reply = DabdabaUITests::Json(TEXT(R"({"challans":[{"id":"a","offence_id":"no_helmet","amount":1000,"paid_ms":null},{"id":"b","offence_id":"overspeed","amount":2000,"paid_ms":1700000000000},{"id":"c","offence_id":"no_puc","amount":500,"overdue":true}]})"));
	if (!TestTrue(TEXT("json"), Reply.IsValid()))
	{
		return false;
	}
	TArray<FDabdabaChallan> Challans;
	FDabdabaChallan::Parse(*Reply, Challans);
	int64 Total = 0;
	const TArray<FString> Ids = FDabdabaChallan::Payable(Challans, Total);
	TestTrue(TEXT("only the unpaid ones"), Ids == TArray<FString>{ TEXT("a"), TEXT("c") });
	TestEqual(TEXT("their total"), Total, static_cast<int64>(1500));
	TArray<FDabdabaChallan> Many;
	Many.SetNum(60);
	TestEqual(TEXT("fifty in one call"), FDabdabaChallan::Payable(Many, Total).Num(), 50);

	TestEqual(TEXT("fuel that fits"), UDabdabaFuelScreen::UnitsThatFit(3.2, 10.0), 6);
	TestEqual(TEXT("full tank"), UDabdabaFuelScreen::UnitsThatFit(10.0, 10.0), 0);

	const TSharedPtr<FJsonObject> Inventory = DabdabaUITests::Json(TEXT(R"({"garage_slots":3,"vehicles":[{"id":"v1","vehicle_row":"scooter_110","plate":"MH 01 AB 1234"}]})"));
	TArray<FDabdabaOwnedVehicle> Vehicles;
	int32 Slots = 0;
	FDabdabaOwnedVehicle::Parse(*Inventory, Vehicles, Slots);
	TestTrue(TEXT("garage"), Slots == 3 && Vehicles.Num() == 1 && Vehicles[0].Row == TEXT("scooter_110"));

	FDabdabaStoreOffer Offer;
	Offer.Kind = TEXT("emote");
	Offer.Collection = TEXT("holi");
	TestTrue(TEXT("store tabs"), UDabdabaStoreApp::Shows(FString(), Offer) && UDabdabaStoreApp::Shows(TEXT("holi"), Offer) && UDabdabaStoreApp::Shows(TEXT("emote"), Offer) && !UDabdabaStoreApp::Shows(TEXT("outfit"), Offer));

	EDabdabaClothingSlot Worn = EDabdabaClothingSlot::Top;
	TestTrue(TEXT("outerwear"), UDabdabaWardrobeApp::SlotFromId(TEXT("Outerwear"), Worn) && Worn == EDabdabaClothingSlot::Outerwear);
	TestFalse(TEXT("unknown place"), UDabdabaWardrobeApp::SlotFromId(TEXT("tail"), Worn));
	TestTrue(TEXT("period clothes"), UDabdabaWardrobeApp::IsPeriodItem(TEXT("cos_period_1942_coat")));
	TestEqual(TEXT("photo name"), UDabdabaCameraApp::PhotoName(FDateTime(2026, 12, 19, 18, 5, 9)), FString(TEXT("Dabdaba_20261219_180509.png")));
	return true;
}

#endif
