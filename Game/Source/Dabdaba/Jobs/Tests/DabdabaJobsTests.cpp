// Copyright DABDABA. All rights reserved.

#include "Law/Tests/DabdabaLawTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Character/DabdabaProgressionComponent.h"
#include "Jobs/DabdabaJobBase.h"
#include "Jobs/DabdabaJobComponent.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Jobs/DabdabaMechanicJob.h"
#include "Jobs/DabdabaVendorJob.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaTripMeterTest, "Dabdaba.Jobs.TripMeter", DabdabaLawTest::Flags)
bool FDabdabaTripMeterTest::RunTest(const FString&)
{
	FDabdabaTripMeter Trip;
	Trip.Start(FVector::ZeroVector, 0.0);
	// 36 km/h for ten seconds: 100 m.
	for (int32 Second = 1; Second <= 10; ++Second)
	{
		Trip.Sample(FVector(Second * 1000.0, 0.0, 0.0), Second, 75.0, 15.0);
	}
	TestTrue(TEXT("Distance"), FMath::IsNearlyEqual(Trip.DistanceM, 100.0, 0.01));
	TestTrue(TEXT("Top speed"), FMath::IsNearlyEqual(Trip.MaxSpeedKmh, 36.0, 0.01));
	TestFalse(TEXT("No crash yet"), Trip.bCrashed);

	Trip.Sample(FVector(1000000.0, 0.0, 0.0), 11.0, 75.0, 15.0);
	TestTrue(TEXT("A teleport adds no distance"), FMath::IsNearlyEqual(Trip.DistanceM, 100.0, 0.01));

	Trip.Sample(FVector(1000000.0, 0.0, 0.0), 11.5, 75.0, 15.0);
	TestTrue(TEXT("Stopping from 36 km/h in half a second is a crash"), Trip.bCrashed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaJobGatingTest, "Dabdaba.Jobs.Gating", DabdabaLawTest::Flags)
bool FDabdabaJobGatingTest::RunTest(const FString&)
{
	DabdabaLawTest::FTestWorld Test;
	ADabdabaCharacter* Worker = Test.SpawnCharacter(FVector::ZeroVector);
	DabdabaLawTest::FTestWorld::Give<UDabdabaJobComponent>(Worker);
	UDabdabaJobSubsystem* Jobs = Test.World->GetSubsystem<UDabdabaJobSubsystem>();

	FDabdabaJobRow Row;
	Row.UnlockLevel = 1;
	TestTrue(TEXT("An open job passes"), Jobs->CheckGates(Worker, Row) == dabdaba::rules::EJobGate::Ok);
	Row.UnlockLevel = 50;
	TestTrue(TEXT("A level gate blocks"), Jobs->CheckGates(Worker, Row) != dabdaba::rules::EJobGate::Ok);
	Row.UnlockLevel = 1;
	Row.RequiresLicence = TEXT("auto");
	TestTrue(TEXT("A licence gate blocks"), Jobs->CheckGates(Worker, Row) != dabdaba::rules::EJobGate::Ok);
	Row.RequiresLicence.Empty();
	Row.RequiresFaction = TEXT("police");
	TestTrue(TEXT("A faction gate blocks"), Jobs->CheckGates(Worker, Row) != dabdaba::rules::EJobGate::Ok);

	FText Reason;
	TestFalse(TEXT("An unknown job cannot start"), Jobs->StartShift(Worker, TEXT("astronaut"), Reason));
	TestFalse(TEXT("The player is told why"), Reason.IsEmpty());
	TestFalse(TEXT("Guide work needs the site's licence"), Jobs->CanWorkAsGuide(TEXT("H999"), Reason));
	TestTrue(TEXT("Every version-1 job has a class"), UDabdabaJobSubsystem::GetJobClass(DabdabaJobIds::AutoDriver) != nullptr
		&& UDabdabaJobSubsystem::GetJobClass(DabdabaJobIds::StreetCourier) != nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaMinigameTest, "Dabdaba.Jobs.MechanicScore", DabdabaLawTest::Flags)
bool FDabdabaMinigameTest::RunTest(const FString&)
{
	const TArray<double> Beats = {1.0, 2.0, 3.0, 4.0};
	TestEqual(TEXT("Perfect taps"), UDabdabaMechanicJob::ScoreTaps(Beats, Beats, 0.35), 100.0);
	TestEqual(TEXT("No taps"), UDabdabaMechanicJob::ScoreTaps(Beats, {}, 0.35), 0.0);
	TestTrue(TEXT("One tap cannot count for every beat"), UDabdabaMechanicJob::ScoreTaps(Beats, {1.0}, 10.0) <= 50.0);
	TestTrue(TEXT("Cheap carts draw more customers"), UDabdabaVendorJob::CustomersPerMinute(4.0, 60.0) > UDabdabaVendorJob::CustomersPerMinute(4.0, 120.0));
	TestEqual(TEXT("Nobody pays 150 percent"), UDabdabaVendorJob::CustomersPerMinute(4.0, 150.0), 0.0);

	FDabdabaJobRow Row;
	Row.TaskMinPricePercent = 60.f;
	Row.TaskMaxMarkupPercent = 50.f;
	TestEqual(TEXT("A price never rounds below the legal floor"), DabdabaJobs::UnitPrice(15.0, 60.0, Row), 9);
	TestEqual(TEXT("Nor above the ceiling"), DabdabaJobs::UnitPrice(15.0, 150.0, Row), 22);
	return true;
}

#endif
