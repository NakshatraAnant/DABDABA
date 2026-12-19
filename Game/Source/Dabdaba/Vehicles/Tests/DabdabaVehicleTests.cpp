// Copyright DABDABA. All rights reserved.

#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Vehicles/DabdabaRtoTest.h"
#include "Vehicles/DabdabaVehicleDamageComponent.h"
#include "Vehicles/DabdabaVehicleDocumentsComponent.h"
#include "Vehicles/DabdabaVehicleFuelComponent.h"
#include "Vehicles/DabdabaVehicleSetup.h"
#include "Vehicles/DabdabaVehicleTypes.h"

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
		const UDataTable* Table = UDabdabaContentSubsystem::BuildTableFromJson(GetTransientPackage(), Row, Json, FName(Name), Problems);
		Test.TestNotNull(FString::Printf(TEXT("%s table"), Name), Table);
		return Table;
	}

	/** A server-side actor to carry the components; it needs no mesh. */
	class FVehicleWorld
	{
	public:
		FVehicleWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("DabdabaVehicleTest"));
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

	FDabdabaVehicleDocuments ParseDocuments(const TCHAR* Text)
	{
		TSharedPtr<FJsonObject> Json;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		return FJsonSerializer::Deserialize(Reader, Json) && Json.IsValid() ? FDabdabaVehicleDocuments::FromJson(*Json) : FDabdabaVehicleDocuments();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaVehicleSetupTest, "Dabdaba.Vehicles.Setup.EveryVehicle", VehicleTestFlags)
bool FDabdabaVehicleSetupTest::RunTest(const FString&)
{
	const UDataTable* Vehicles = LoadTable(*this, FDabdabaVehicleRow::StaticStruct(), TEXT("Vehicles"));
	const UDataTable* Physics = LoadTable(*this, FDabdabaVehiclePhysicsRow::StaticStruct(), TEXT("VehiclePhysics"));
	if (!Vehicles || !Physics)
	{
		return false;
	}
	for (const FName& Id : Vehicles->GetRowNames())
	{
		const FDabdabaVehicleRow* Row = Vehicles->FindRow<FDabdabaVehicleRow>(Id, TEXT("test"));
		const FDabdabaVehiclePhysicsRow* PhysicsRow = Physics->FindRow<FDabdabaVehiclePhysicsRow>(Id, TEXT("test"), false);
		if (!TestNotNull(FString::Printf(TEXT("%s has physics"), *Id.ToString()), PhysicsRow))
		{
			continue;
		}
		const FDabdabaVehicleSetup Setup = FDabdabaVehicleSetup::Build(*Row, *PhysicsRow);
		TestEqual(FString::Printf(TEXT("%s is drivable"), *Id.ToString()), Setup.Validate(), FString());
		const int32 Wheels = Setup.Class == EDabdabaVehicleClass::TwoWheeler ? 2 : Setup.Class == EDabdabaVehicleClass::ThreeWheeler ? 3 : 4;
		TestEqual(FString::Printf(TEXT("%s wheels"), *Id.ToString()), Setup.Wheels.Num(), Wheels);
		TestTrue(FString::Printf(TEXT("%s has a driven wheel"), *Id.ToString()), Setup.Wheels.ContainsByPredicate([](const FDabdabaWheelSpec& Wheel) { return Wheel.bDriven; }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaVehicleFuelTest, "Dabdaba.Vehicles.Fuel.BurnsAndRunsOut", VehicleTestFlags)
bool FDabdabaVehicleFuelTest::RunTest(const FString&)
{
	const UDataTable* Vehicles = LoadTable(*this, FDabdabaVehicleRow::StaticStruct(), TEXT("Vehicles"));
	const UDataTable* Physics = LoadTable(*this, FDabdabaVehiclePhysicsRow::StaticStruct(), TEXT("VehiclePhysics"));
	const FDabdabaVehicleRow* Row = Vehicles ? Vehicles->FindRow<FDabdabaVehicleRow>(TEXT("bike_commuter_100"), TEXT("test")) : nullptr;
	const FDabdabaVehiclePhysicsRow* PhysicsRow = Physics ? Physics->FindRow<FDabdabaVehiclePhysicsRow>(TEXT("bike_commuter_100"), TEXT("test")) : nullptr;
	if (!Row || !PhysicsRow)
	{
		return false;
	}
	FVehicleWorld Scene;
	UDabdabaVehicleFuelComponent* Fuel = Scene.Add<UDabdabaVehicleFuelComponent>();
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaVehicleDamageTest, "Dabdaba.Vehicles.Damage.CrashAndRepair", VehicleTestFlags)
bool FDabdabaVehicleDamageTest::RunTest(const FString&)
{
	const UDataTable* Vehicles = LoadTable(*this, FDabdabaVehicleRow::StaticStruct(), TEXT("Vehicles"));
	const UDataTable* Physics = LoadTable(*this, FDabdabaVehiclePhysicsRow::StaticStruct(), TEXT("VehiclePhysics"));
	const UDataTable* Breakdowns = LoadTable(*this, FDabdabaBreakdownRow::StaticStruct(), TEXT("VehicleBreakdowns"));
	const FDabdabaVehicleRow* Row = Vehicles ? Vehicles->FindRow<FDabdabaVehicleRow>(TEXT("car_hatch"), TEXT("test")) : nullptr;
	const FDabdabaVehiclePhysicsRow* PhysicsRow = Physics ? Physics->FindRow<FDabdabaVehiclePhysicsRow>(TEXT("car_hatch"), TEXT("test")) : nullptr;
	const FDabdabaBreakdownRow* BreakdownRow = Breakdowns ? Breakdowns->FindRow<FDabdabaBreakdownRow>(TEXT("car"), TEXT("test")) : nullptr;
	if (!Row || !PhysicsRow || !BreakdownRow)
	{
		return false;
	}
	FVehicleWorld Scene;
	UDabdabaVehicleDamageComponent* Damage = Scene.Add<UDabdabaVehicleDamageComponent>();
	Damage->Configure(*Row, *PhysicsRow, *BreakdownRow);
	Damage->RandomUnit = [] { return 0.999f; };
	TestTrue(TEXT("new vehicle is sound"), Damage->GetBreakdown() == EDabdabaBreakdown::None);

	FDabdabaCrashInfo Crash;
	Crash.DeltaVKmh = 35.f;
	Crash.SpeedKmh = 40.f;
	Crash.Panel = EDabdabaVehiclePanel::Front;
	Damage->ApplyCrash(Crash);
	const int32 Front = static_cast<int32>(EDabdabaVehiclePanel::Front);
	const int32 Rear = static_cast<int32>(EDabdabaVehiclePanel::Rear);
	if (TestTrue(TEXT("panels tracked"), Damage->GetCondition().Panels.Num() > Rear))
	{
		TestTrue(TEXT("the front is damaged"), Damage->GetCondition().Panels[Front] < 1.f);
		TestTrue(TEXT("the front is worse than the rear"), Damage->GetCondition().Panels[Front] < Damage->GetCondition().Panels[Rear]);
		TestTrue(TEXT("panel work"), Damage->ApplyRepair(TEXT("body_panel")));
	}
	Damage->SetBreakdown(EDabdabaBreakdown::Puncture);
	TestTrue(TEXT("a flat tyre limps"), Damage->GetPowerFactor() > 0.f && Damage->GetPowerFactor() < 1.f);
	TestTrue(TEXT("puncture repair"), Damage->ApplyRepair(TEXT("puncture")));
	TestTrue(TEXT("back on the road"), Damage->GetBreakdown() == EDabdabaBreakdown::None);
	TestFalse(TEXT("unknown repair refused"), Damage->ApplyRepair(TEXT("magic")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaVehicleRestoreTest, "Dabdaba.Vehicles.Damage.RestoreSavedState", VehicleTestFlags)
bool FDabdabaVehicleRestoreTest::RunTest(const FString&)
{
	const UDataTable* Vehicles = LoadTable(*this, FDabdabaVehicleRow::StaticStruct(), TEXT("Vehicles"));
	const UDataTable* Physics = LoadTable(*this, FDabdabaVehiclePhysicsRow::StaticStruct(), TEXT("VehiclePhysics"));
	const UDataTable* Breakdowns = LoadTable(*this, FDabdabaBreakdownRow::StaticStruct(), TEXT("VehicleBreakdowns"));
	const FDabdabaVehicleRow* Row = Vehicles ? Vehicles->FindRow<FDabdabaVehicleRow>(TEXT("car_hatch"), TEXT("test")) : nullptr;
	const FDabdabaVehiclePhysicsRow* PhysicsRow = Physics ? Physics->FindRow<FDabdabaVehiclePhysicsRow>(TEXT("car_hatch"), TEXT("test")) : nullptr;
	const FDabdabaBreakdownRow* BreakdownRow = Breakdowns ? Breakdowns->FindRow<FDabdabaBreakdownRow>(TEXT("car"), TEXT("test")) : nullptr;
	if (!Row || !PhysicsRow || !BreakdownRow)
	{
		return false;
	}
	FVehicleWorld Scene;
	UDabdabaVehicleDamageComponent* Damage = Scene.Add<UDabdabaVehicleDamageComponent>();
	Damage->Configure(*Row, *PhysicsRow, *BreakdownRow);
	FDabdabaVehicleCondition Saved;
	Saved.Panels = {0.4f};
	Saved.Engine = 7.f;
	Saved.Battery = 0.2f;
	Saved.KmSinceService = -5.f;
	Saved.Breakdown = EDabdabaBreakdown::Puncture;
	Damage->Restore(Saved);
	const FDabdabaVehicleCondition& Now = Damage->GetExactCondition();
	TestEqual(TEXT("dented panel kept"), Now.Panels[0], 0.4f, 0.001f);
	TestEqual(TEXT("every panel still tracked"), Now.Panels.Num(), static_cast<int32>(EDabdabaVehiclePanel::MAX));
	TestEqual(TEXT("engine clamped"), Now.Engine, 1.f, 0.001f);
	TestEqual(TEXT("battery kept"), Now.Battery, 0.2f, 0.001f);
	TestTrue(TEXT("distance never negative"), Now.KmSinceService >= 0.f);
	TestTrue(TEXT("puncture kept"), Damage->GetBreakdown() == EDabdabaBreakdown::Puncture);
	Saved.Breakdown = EDabdabaBreakdown::Overheated;
	Damage->Restore(Saved);
	TestTrue(TEXT("a parked engine cools down"), Damage->GetBreakdown() == EDabdabaBreakdown::None);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaVehicleDocumentsTest, "Dabdaba.Vehicles.Documents.ParseAndCheck", VehicleTestFlags)
bool FDabdabaVehicleDocumentsTest::RunTest(const FString&)
{
	using D = UDabdabaVehicleDocumentsComponent;
	using C = dabdaba::rules::ELicenceCheck;
	const FDabdabaVehicleDocuments Papers = ParseDocuments(TEXT(R"({"vehicle":{"plate":"MH-99-AB-1234"},"registered":true,"driver_is_owner":true,
		"insurance":{"required":true,"valid":false},"puc":{"required":true,"valid":true},
		"licence":{"status":"valid","classes":[{"licence_class":"mcwg","kind":"full"},{"licence_class":"lmv","kind":"learner"}]},"unpaid_challans":2})"));
	TestTrue(TEXT("known"), Papers.bKnown);
	TestTrue(TEXT("registered"), Papers.bRegistered);
	TestFalse(TEXT("insurance lapsed"), Papers.bInsuranceValid);
	TestTrue(TEXT("PUC valid"), Papers.bPucValid);
	TestEqual(TEXT("unpaid challans"), Papers.UnpaidChallans, 2);
	TestTrue(TEXT("bike allowed"), D::CheckDriver(Papers, EDabdabaLicenceClass::Mcwg, false, 1) == C::Ok);
	TestTrue(TEXT("learner with an L plate, alone"), D::CheckDriver(Papers, EDabdabaLicenceClass::Lmv, true, 0) == C::Ok);
	TestTrue(TEXT("learner without an L plate"), D::CheckDriver(Papers, EDabdabaLicenceClass::Lmv, false, 0) == C::LearnerWithoutLPlate);
	TestTrue(TEXT("auto needs its own class"), D::CheckDriver(Papers, EDabdabaLicenceClass::Auto, false, 0) == C::WrongClass);

	const FDabdabaVehicleDocuments Suspended = ParseDocuments(TEXT(R"({"licence":{"status":"suspended","classes":[{"licence_class":"mcwg","kind":"full"}]}})"));
	TestTrue(TEXT("suspended"), D::CheckDriver(Suspended, EDabdabaLicenceClass::Mcwg, false, 0) == C::Suspended);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaRtoPaperTest, "Dabdaba.Vehicles.Rto.PaperAndGates", VehicleTestFlags)
bool FDabdabaRtoPaperTest::RunTest(const FString&)
{
	if (const UDataTable* Questions = LoadTable(*this, FDabdabaRtoQuestionRow::StaticStruct(), TEXT("RtoQuestions")))
	{
		const TArray<FName> Paper = UDabdabaRtoTestComponent::MakePaper(*Questions, 15, 42);
		TestEqual(TEXT("15 questions"), Paper.Num(), 15);
		TestEqual(TEXT("no question twice"), TSet<FName>(Paper).Num(), 15);
		TestTrue(TEXT("same seed, same paper"), Paper == UDabdabaRtoTestComponent::MakePaper(*Questions, 15, 42));
		TestFalse(TEXT("another seed, another paper"), Paper == UDabdabaRtoTestComponent::MakePaper(*Questions, 15, 43));
	}

	FVehicleWorld Scene;
	ADabdabaRtoCourse* Course = Scene.World->SpawnActor<ADabdabaRtoCourse>();
	FDabdabaRtoGate Gate;
	Gate.Transform = FTransform(FVector(1000.0, 0.0, 0.0));
	Course->Gates = {Gate};
	TestEqual(TEXT("crossed"), Course->FindCrossedGate(FVector(950.0, 0.0, 50.0), FVector(1050.0, 0.0, 50.0)), 0);
	TestEqual(TEXT("backwards does not count"), Course->FindCrossedGate(FVector(1050.0, 0.0, 50.0), FVector(950.0, 0.0, 50.0)), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("beside the gate does not count"), Course->FindCrossedGate(FVector(950.0, 300.0, 50.0), FVector(1050.0, 300.0, 50.0)), static_cast<int32>(INDEX_NONE));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
