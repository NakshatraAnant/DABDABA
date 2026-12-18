// Copyright [Working title]. All rights reserved.

#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Vehicles/BharatRtoTest.h"
#include "Vehicles/BharatVehicleDamageComponent.h"
#include "Vehicles/BharatVehicleDocumentsComponent.h"
#include "Vehicles/BharatVehicleFuelComponent.h"
#include "Vehicles/BharatVehicleSetup.h"
#include "Vehicles/BharatVehicleTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags VehicleTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter;

	const UDataTable* LoadTable(FAutomationTestBase& Test, UScriptStruct* Row, const TCHAR* Name)
	{
		FString Json;
		if (!Test.TestTrue(FString::Printf(TEXT("%s.json is generated"), Name), FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("Data/Generated") / Name + TEXT(".json")))))
		{
			return nullptr;
		}
		TArray<FString> Problems;
		const UDataTable* Table = UBharatContentSubsystem::BuildTableFromJson(GetTransientPackage(), Row, Json, FName(Name), Problems);
		Test.TestNotNull(FString::Printf(TEXT("%s table"), Name), Table);
		return Table;
	}

	/** A server-side actor to carry the components; it needs no mesh. */
	class FVehicleWorld
	{
	public:
		FVehicleWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("BharatVehicleTest"));
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			Owner = World->SpawnActor<AActor>();
		}
		~FVehicleWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		template <typename TComponent>
		TComponent* Add()
		{
			TComponent* Component = NewObject<TComponent>(Owner);
			Owner->AddInstanceComponent(Component);
			Component->RegisterComponent();
			return Component;
		}
		UWorld* World = nullptr;
		AActor* Owner = nullptr;
	};

	FBharatVehicleDocuments ParseDocuments(const TCHAR* Text)
	{
		TSharedPtr<FJsonObject> Json;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		return FJsonSerializer::Deserialize(Reader, Json) && Json.IsValid() ? FBharatVehicleDocuments::FromJson(*Json) : FBharatVehicleDocuments();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatVehicleSetupTest, "Bharat.Vehicles.Setup.EveryVehicle", VehicleTestFlags)
bool FBharatVehicleSetupTest::RunTest(const FString&)
{
	const UDataTable* Vehicles = LoadTable(*this, FBharatVehicleRow::StaticStruct(), TEXT("Vehicles"));
	const UDataTable* Physics = LoadTable(*this, FBharatVehiclePhysicsRow::StaticStruct(), TEXT("VehiclePhysics"));
	if (!Vehicles || !Physics)
	{
		return false;
	}
	for (const FName& Id : Vehicles->GetRowNames())
	{
		const FBharatVehicleRow* Row = Vehicles->FindRow<FBharatVehicleRow>(Id, TEXT("test"));
		const FBharatVehiclePhysicsRow* PhysicsRow = Physics->FindRow<FBharatVehiclePhysicsRow>(Id, TEXT("test"), false);
		if (!TestNotNull(FString::Printf(TEXT("%s has physics"), *Id.ToString()), PhysicsRow))
		{
			continue;
		}
		const FBharatVehicleSetup Setup = FBharatVehicleSetup::Build(*Row, *PhysicsRow);
		TestEqual(FString::Printf(TEXT("%s is drivable"), *Id.ToString()), Setup.Validate(), FString());
		const int32 Wheels = Setup.Class == EBharatVehicleClass::TwoWheeler ? 2 : Setup.Class == EBharatVehicleClass::ThreeWheeler ? 3 : 4;
		TestEqual(FString::Printf(TEXT("%s wheels"), *Id.ToString()), Setup.Wheels.Num(), Wheels);
		TestTrue(FString::Printf(TEXT("%s has a driven wheel"), *Id.ToString()), Setup.Wheels.ContainsByPredicate([](const FBharatWheelSpec& Wheel) { return Wheel.bDriven; }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatVehicleFuelTest, "Bharat.Vehicles.Fuel.BurnsAndRunsOut", VehicleTestFlags)
bool FBharatVehicleFuelTest::RunTest(const FString&)
{
	const UDataTable* Vehicles = LoadTable(*this, FBharatVehicleRow::StaticStruct(), TEXT("Vehicles"));
	const UDataTable* Physics = LoadTable(*this, FBharatVehiclePhysicsRow::StaticStruct(), TEXT("VehiclePhysics"));
	const FBharatVehicleRow* Row = Vehicles ? Vehicles->FindRow<FBharatVehicleRow>(TEXT("bike_commuter_100"), TEXT("test")) : nullptr;
	const FBharatVehiclePhysicsRow* PhysicsRow = Physics ? Physics->FindRow<FBharatVehiclePhysicsRow>(TEXT("bike_commuter_100"), TEXT("test")) : nullptr;
	if (!Row || !PhysicsRow)
	{
		return false;
	}
	FVehicleWorld Scene;
	UBharatVehicleFuelComponent* Fuel = Scene.Add<UBharatVehicleFuelComponent>();
	Fuel->Configure(*Row, *PhysicsRow, 1.f);
	TestEqual(TEXT("starts full"), Fuel->GetUnits(), Fuel->GetTankUnits(), 0.01f);
	const float Before = Fuel->GetUnits();
	Fuel->Consume(10.f, 0.4f, 70.f, 900.f);
	TestTrue(TEXT("driving burns fuel"), Fuel->GetUnits() < Before);
	TestTrue(TEXT("a commuter bike burns well under a litre in 10 km"), Before - Fuel->GetUnits() < 1.f);
	Fuel->Consume(5000.f, 1.f, 70.f, 360000.f);
	TestTrue(TEXT("runs out"), Fuel->IsEmpty());
	TestTrue(TEXT("never below zero"), Fuel->GetUnits() >= 0.f);
	Fuel->SetUnits(10000.f);
	TestTrue(TEXT("never above the tank"), Fuel->GetUnits() <= Fuel->GetTankUnits());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatVehicleDamageTest, "Bharat.Vehicles.Damage.CrashAndRepair", VehicleTestFlags)
bool FBharatVehicleDamageTest::RunTest(const FString&)
{
	const UDataTable* Vehicles = LoadTable(*this, FBharatVehicleRow::StaticStruct(), TEXT("Vehicles"));
	const UDataTable* Physics = LoadTable(*this, FBharatVehiclePhysicsRow::StaticStruct(), TEXT("VehiclePhysics"));
	const UDataTable* Breakdowns = LoadTable(*this, FBharatBreakdownRow::StaticStruct(), TEXT("VehicleBreakdowns"));
	const FBharatVehicleRow* Row = Vehicles ? Vehicles->FindRow<FBharatVehicleRow>(TEXT("car_hatch"), TEXT("test")) : nullptr;
	const FBharatVehiclePhysicsRow* PhysicsRow = Physics ? Physics->FindRow<FBharatVehiclePhysicsRow>(TEXT("car_hatch"), TEXT("test")) : nullptr;
	const FBharatBreakdownRow* BreakdownRow = Breakdowns ? Breakdowns->FindRow<FBharatBreakdownRow>(TEXT("car"), TEXT("test")) : nullptr;
	if (!Row || !PhysicsRow || !BreakdownRow)
	{
		return false;
	}
	FVehicleWorld Scene;
	UBharatVehicleDamageComponent* Damage = Scene.Add<UBharatVehicleDamageComponent>();
	Damage->Configure(*Row, *PhysicsRow, *BreakdownRow);
	Damage->RandomUnit = [] { return 0.999f; };
	TestTrue(TEXT("new vehicle is sound"), Damage->GetBreakdown() == EBharatBreakdown::None);

	FBharatCrashInfo Crash;
	Crash.DeltaVKmh = 35.f;
	Crash.SpeedKmh = 40.f;
	Crash.Panel = EBharatVehiclePanel::Front;
	Damage->ApplyCrash(Crash);
	const int32 Front = static_cast<int32>(EBharatVehiclePanel::Front);
	const int32 Rear = static_cast<int32>(EBharatVehiclePanel::Rear);
	if (TestTrue(TEXT("panels tracked"), Damage->GetCondition().Panels.Num() > Rear))
	{
		TestTrue(TEXT("the front is damaged"), Damage->GetCondition().Panels[Front] < 1.f);
		TestTrue(TEXT("the front is worse than the rear"), Damage->GetCondition().Panels[Front] < Damage->GetCondition().Panels[Rear]);
		TestTrue(TEXT("panel work"), Damage->ApplyRepair(TEXT("body_panel")));
	}
	Damage->SetBreakdown(EBharatBreakdown::Puncture);
	TestTrue(TEXT("a flat tyre limps"), Damage->GetPowerFactor() > 0.f && Damage->GetPowerFactor() < 1.f);
	TestTrue(TEXT("puncture repair"), Damage->ApplyRepair(TEXT("puncture")));
	TestTrue(TEXT("back on the road"), Damage->GetBreakdown() == EBharatBreakdown::None);
	TestFalse(TEXT("unknown repair refused"), Damage->ApplyRepair(TEXT("magic")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatVehicleRestoreTest, "Bharat.Vehicles.Damage.RestoreSavedState", VehicleTestFlags)
bool FBharatVehicleRestoreTest::RunTest(const FString&)
{
	const UDataTable* Vehicles = LoadTable(*this, FBharatVehicleRow::StaticStruct(), TEXT("Vehicles"));
	const UDataTable* Physics = LoadTable(*this, FBharatVehiclePhysicsRow::StaticStruct(), TEXT("VehiclePhysics"));
	const UDataTable* Breakdowns = LoadTable(*this, FBharatBreakdownRow::StaticStruct(), TEXT("VehicleBreakdowns"));
	const FBharatVehicleRow* Row = Vehicles ? Vehicles->FindRow<FBharatVehicleRow>(TEXT("car_hatch"), TEXT("test")) : nullptr;
	const FBharatVehiclePhysicsRow* PhysicsRow = Physics ? Physics->FindRow<FBharatVehiclePhysicsRow>(TEXT("car_hatch"), TEXT("test")) : nullptr;
	const FBharatBreakdownRow* BreakdownRow = Breakdowns ? Breakdowns->FindRow<FBharatBreakdownRow>(TEXT("car"), TEXT("test")) : nullptr;
	if (!Row || !PhysicsRow || !BreakdownRow)
	{
		return false;
	}
	FVehicleWorld Scene;
	UBharatVehicleDamageComponent* Damage = Scene.Add<UBharatVehicleDamageComponent>();
	Damage->Configure(*Row, *PhysicsRow, *BreakdownRow);
	FBharatVehicleCondition Saved;
	Saved.Panels = {0.4f};
	Saved.Engine = 7.f;
	Saved.Battery = 0.2f;
	Saved.KmSinceService = -5.f;
	Saved.Breakdown = EBharatBreakdown::Puncture;
	Damage->Restore(Saved);
	const FBharatVehicleCondition& Now = Damage->GetExactCondition();
	TestEqual(TEXT("dented panel kept"), Now.Panels[0], 0.4f, 0.001f);
	TestEqual(TEXT("every panel still tracked"), Now.Panels.Num(), static_cast<int32>(EBharatVehiclePanel::MAX));
	TestEqual(TEXT("engine clamped"), Now.Engine, 1.f, 0.001f);
	TestEqual(TEXT("battery kept"), Now.Battery, 0.2f, 0.001f);
	TestTrue(TEXT("distance never negative"), Now.KmSinceService >= 0.f);
	TestTrue(TEXT("puncture kept"), Damage->GetBreakdown() == EBharatBreakdown::Puncture);
	Saved.Breakdown = EBharatBreakdown::Overheated;
	Damage->Restore(Saved);
	TestTrue(TEXT("a parked engine cools down"), Damage->GetBreakdown() == EBharatBreakdown::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatVehicleDocumentsTest, "Bharat.Vehicles.Documents.ParseAndCheck", VehicleTestFlags)
bool FBharatVehicleDocumentsTest::RunTest(const FString&)
{
	using D = UBharatVehicleDocumentsComponent;
	using C = bharat::rules::ELicenceCheck;
	const FBharatVehicleDocuments Papers = ParseDocuments(TEXT(R"({"vehicle":{"plate":"MH-99-AB-1234"},"registered":true,"driver_is_owner":true,
		"insurance":{"required":true,"valid":false},"puc":{"required":true,"valid":true},
		"licence":{"status":"valid","classes":[{"licence_class":"mcwg","kind":"full"},{"licence_class":"lmv","kind":"learner"}]},"unpaid_challans":2})"));
	TestTrue(TEXT("known"), Papers.bKnown);
	TestTrue(TEXT("registered"), Papers.bRegistered);
	TestFalse(TEXT("insurance lapsed"), Papers.bInsuranceValid);
	TestTrue(TEXT("PUC valid"), Papers.bPucValid);
	TestEqual(TEXT("unpaid challans"), Papers.UnpaidChallans, 2);
	TestTrue(TEXT("bike allowed"), D::CheckDriver(Papers, EBharatLicenceClass::Mcwg, false, 1) == C::Ok);
	TestTrue(TEXT("learner with an L plate, alone"), D::CheckDriver(Papers, EBharatLicenceClass::Lmv, true, 0) == C::Ok);
	TestTrue(TEXT("learner without an L plate"), D::CheckDriver(Papers, EBharatLicenceClass::Lmv, false, 0) == C::LearnerWithoutLPlate);
	TestTrue(TEXT("auto needs its own class"), D::CheckDriver(Papers, EBharatLicenceClass::Auto, false, 0) == C::WrongClass);

	const FBharatVehicleDocuments Suspended = ParseDocuments(TEXT(R"({"licence":{"status":"suspended","classes":[{"licence_class":"mcwg","kind":"full"}]}})"));
	TestTrue(TEXT("suspended"), D::CheckDriver(Suspended, EBharatLicenceClass::Mcwg, false, 0) == C::Suspended);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatRtoPaperTest, "Bharat.Vehicles.Rto.PaperAndGates", VehicleTestFlags)
bool FBharatRtoPaperTest::RunTest(const FString&)
{
	if (const UDataTable* Questions = LoadTable(*this, FBharatRtoQuestionRow::StaticStruct(), TEXT("RtoQuestions")))
	{
		const TArray<FName> Paper = UBharatRtoTestComponent::MakePaper(*Questions, 15, 42);
		TestEqual(TEXT("15 questions"), Paper.Num(), 15);
		TestEqual(TEXT("no question twice"), TSet<FName>(Paper).Num(), 15);
		TestTrue(TEXT("same seed, same paper"), Paper == UBharatRtoTestComponent::MakePaper(*Questions, 15, 42));
		TestFalse(TEXT("another seed, another paper"), Paper == UBharatRtoTestComponent::MakePaper(*Questions, 15, 43));
	}

	FVehicleWorld Scene;
	ABharatRtoCourse* Course = Scene.World->SpawnActor<ABharatRtoCourse>();
	FBharatRtoGate Gate;
	Gate.Transform = FTransform(FVector(1000.0, 0.0, 0.0));
	Course->Gates = {Gate};
	TestEqual(TEXT("crossed"), Course->FindCrossedGate(FVector(950.0, 0.0, 50.0), FVector(1050.0, 0.0, 50.0)), 0);
	TestEqual(TEXT("backwards does not count"), Course->FindCrossedGate(FVector(1050.0, 0.0, 50.0), FVector(950.0, 0.0, 50.0)), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("beside the gate does not count"), Course->FindCrossedGate(FVector(950.0, 300.0, 50.0), FVector(1050.0, 300.0, 50.0)), static_cast<int32>(INDEX_NONE));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
