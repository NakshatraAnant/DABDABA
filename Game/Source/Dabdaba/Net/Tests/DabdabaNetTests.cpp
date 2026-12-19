// Copyright Dabdaba project. All rights reserved.

#include "Backend/DabdabaBackendJson.h"
#include "Character/DabdabaMoveValidator.h"
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"
#include "Net/DabdabaGameMode.h"
#include "Net/DabdabaGameState.h"
#include "Net/DabdabaLagTest.h"
#include "Net/DabdabaServerTravelSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags NetTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaLagMovementTest, "Dabdaba.Net.MovementUnderLag", NetTestFlags)
bool FDabdabaLagMovementTest::RunTest(const FString&)
{
	// Acceptance case: 150 ms round trip, 1% loss, one minute of running about.
	for (int32 Seed = 1; Seed <= 20; ++Seed)
	{
		const FDabdabaLagSimulationResult Honest = DabdabaLagTest::SimulateMovement(FDabdabaLagProfile(), 60.0, Seed);
		TestTrue(TEXT("Client and server agree in the end"), Honest.FinalErrorCm < 2.0);
		TestEqual(TEXT("An honest player has no violations"), Honest.Violations, 0);
		TestTrue(TEXT("Corrections stay below half a metre"), Honest.LargestCorrectionCm < 50.0);
		TestTrue(TEXT("Fewer than 5% of moves are corrected"), Honest.Corrections * 20 < Honest.MovesSent);

		const FDabdabaLagSimulationResult Cheat = DabdabaLagTest::SimulateMovement(FDabdabaLagProfile(), 60.0, Seed, 3.0);
		TestTrue(TEXT("A speed hack is removed"), Cheat.bKicked);
		TestTrue(TEXT("And never gets ahead on the server"), Cheat.FinalErrorCm < 2.0);
	}
	FDabdabaLagProfile Bad;
	Bad.OneWayLagMs = 200;
	Bad.VarianceMs = 60;
	Bad.LossPercent = 5;
	TestFalse(TEXT("A bad connection alone is not punished"), DabdabaLagTest::SimulateMovement(Bad, 60.0, 4).bKicked);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaMoveValidatorTest, "Dabdaba.Net.MoveValidator", NetTestFlags)
bool FDabdabaMoveValidatorTest::RunTest(const FString&)
{
	using EVerdict = FDabdabaMoveValidator::EVerdict;
	const FDabdabaMoveValidator::FLimits Limits;
	FDabdabaMoveValidator Validator;
	double Time = 1.0;
	TestTrue(TEXT("After a spawn the old place is tolerated"), Validator.CheckMove(FVector(9000.0, 0.0, 0.0), FVector::ZeroVector, Time, 600.f, Limits) == EVerdict::Ok);
	TestTrue(TEXT("The client catches up"), Validator.CheckMove(FVector::ZeroVector, FVector::ZeroVector, Time += 0.033, 600.f, Limits) == EVerdict::Ok);
	TestTrue(TEXT("A jump across the street is a teleport"), Validator.CheckMove(FVector(2000.0, 0.0, 0.0), FVector::ZeroVector, Time += 0.033, 600.f, Limits) == EVerdict::Teleport);
	TestTrue(TEXT("It adds to the score"), Validator.GetScore() > 0.f);
	Validator.CheckMove(FVector::ZeroVector, FVector::ZeroVector, Time += 0.033, 600.f, Limits);
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Validator.CheckMove(FVector::ZeroVector, FVector::ZeroVector, Time += 1.0, 600.f, Limits);
	}
	TestEqual(TEXT("And fades with good behaviour"), Validator.GetScore(), 0.f);
	for (int32 Index = 0; Index < 30; ++Index)
	{
		Validator.CheckMove(FVector(2000.0 + Index, 0.0, 0.0), FVector::ZeroVector, Time += 0.033, 600.f, Limits);
	}
	TestTrue(TEXT("Persistent teleporting reaches the limit"), Validator.IsOverLimit(Limits));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaSpawnPlaceTest, "Dabdaba.Net.SpawnPlace", NetTestFlags)
bool FDabdabaSpawnPlaceTest::RunTest(const FString&)
{
	const auto Decide = [](const TCHAR* Json, bool bReturning)
	{
		const TSharedPtr<FJsonObject> Payload = DabdabaBackendJson::ParseObject(Json);
		return ADabdabaGameMode::DecideSpawnPlace(DabdabaBackendJson::ParseSessionValidation(*Payload), bReturning);
	};
	const TCHAR* const Fresh = TEXT(R"({"user_id":"u","character":{"id":"c"}})");
	const TCHAR* const Homeless = TEXT(R"({"user_id":"u","character":{"id":"c","state":{"position":{"x":1,"y":2,"z":3,"yaw":4}}}})");
	const TCHAR* const Owner = TEXT(R"({"user_id":"u","home":{"flat_id":"f1"},"character":{"id":"c","state":{"position":{"x":1,"y":2,"z":3,"yaw":4}}}})");
	const TCHAR* const Collapsed = TEXT(R"({"user_id":"u","home":{"flat_id":"f1"},"character":{"id":"c","state":{"injuries":{"collapsed":true},"position":{"x":1,"y":2,"z":3,"yaw":4}}}})");
	TestTrue(TEXT("New characters arrive at the station"), Decide(Fresh, false) == EDabdabaSpawnPlace::Station);
	TestTrue(TEXT("Without a home: where they left"), Decide(Homeless, false) == EDabdabaSpawnPlace::LastPosition);
	TestTrue(TEXT("With a home: home"), Decide(Owner, false) == EDabdabaSpawnPlace::Home);
	TestTrue(TEXT("Back from a flashback: the site they left from"), Decide(Owner, true) == EDabdabaSpawnPlace::LastPosition);
	TestTrue(TEXT("After a collapse: hospital, whatever else"), Decide(Collapsed, true) == EDabdabaSpawnPlace::Hospital);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaTravelUrlTest, "Dabdaba.Net.TravelUrls", NetTestFlags)
bool FDabdabaTravelUrlTest::RunTest(const FString&)
{
	TestEqual(TEXT("City URL"), UDabdabaServerTravelSubsystem::MakeCityUrl(TEXT("10.0.0.1:7777"), TEXT("aa.bb-c_d"), TEXT("char-1"), true), FString(TEXT("10.0.0.1:7777?nk=aa.bb-c_d?char=char-1?returning=1")));
	TestEqual(TEXT("Session URL"), UDabdabaServerTravelSubsystem::MakeSessionUrl(TEXT("host.example"), 31000, TEXT("T1")), FString(TEXT("host.example:31000?ticket=T1")));
	TestTrue(TEXT("Options cannot be smuggled in"), UDabdabaServerTravelSubsystem::MakeCityUrl(TEXT("10.0.0.1"), TEXT("a"), TEXT("c?game=x"), false).IsEmpty());
	TestTrue(TEXT("A bad port is refused"), UDabdabaServerTravelSubsystem::MakeSessionUrl(TEXT("host"), 70000, TEXT("T1")).IsEmpty());
	TestTrue(TEXT("Signed out means no URL"), UDabdabaServerTravelSubsystem::MakeCityUrl(TEXT("10.0.0.1"), FString(), TEXT("c"), false).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaClockOffsetTest, "Dabdaba.Net.ClockOffset", NetTestFlags)
bool FDabdabaClockOffsetTest::RunTest(const FString&)
{
	const double First = ADabdabaGameState::ComputeClockOffset(1000, 900.0, 0.2, 0.0, false);
	TestTrue(TEXT("Offset is the difference plus half the trip"), FMath::IsNearlyEqual(First, 100.6, 0.001));
	TestEqual(TEXT("Jitter below 1.5 s does not move the clock"), ADabdabaGameState::ComputeClockOffset(1001, 900.4, 0.2, First, true), First);
	TestTrue(TEXT("A real jump does"), ADabdabaGameState::ComputeClockOffset(1100, 901.0, 0.2, First, true) > First + 50.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
