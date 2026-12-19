// Copyright DABDABA. All rights reserved.

#include "Law/Tests/DabdabaLawTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Law/DabdabaTrafficCamera.h"
#include "Law/DabdabaTrafficLawSubsystem.h"
#include "Law/DabdabaTrafficLawTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaTrafficOffenceTest, "Dabdaba.TrafficLaw.Detection.OnTheRoad", DabdabaLawTest::Flags)
bool FDabdabaTrafficOffenceTest::RunTest(const FString&)
{
	using L = FDabdabaTrafficLawRules;
	FDabdabaTrafficObservation Bike;
	Bike.Class = EDabdabaVehicleClass::TwoWheeler;
	Bike.SpeedKmh = 40.f;
	Bike.bHelmetRequired = true;
	TestEqual(TEXT("a careful rider commits nothing"), L::Evaluate(Bike).Num(), 0);

	Bike.bDriverHelmet = false;
	TestTrue(TEXT("no helmet"), L::Evaluate(Bike).Contains(DabdabaOffences::NoHelmet));
	Bike.SpeedKmh = 0.f;
	TestEqual(TEXT("sitting still without a helmet is fine"), L::Evaluate(Bike).Num(), 0);

	Bike.SpeedKmh = 40.f;
	Bike.bDriverHelmet = true;
	Bike.Occupants = 3;
	Bike.bPillionsHelmet = false;
	TestTrue(TEXT("triple riding"), L::Evaluate(Bike).Contains(DabdabaOffences::TripleRiding));
	TestTrue(TEXT("pillion without a helmet"), L::Evaluate(Bike).Contains(DabdabaOffences::PillionNoHelmet));

	FDabdabaTrafficObservation Car;
	Car.bSeatbeltFitted = true;
	Car.SpeedKmh = 54.f;
	Car.SecondsOverLimit = 10.f;
	TestFalse(TEXT("inside the tolerance"), L::Evaluate(Car).Contains(DabdabaOffences::Overspeed));
	Car.SpeedKmh = 70.f;
	Car.SecondsOverLimit = 0.5f;
	TestFalse(TEXT("a moment over the limit is not enough"), L::Evaluate(Car).Contains(DabdabaOffences::Overspeed));
	Car.SecondsOverLimit = 3.f;
	TestTrue(TEXT("speeding"), L::Evaluate(Car).Contains(DabdabaOffences::Overspeed));
	Car.bDriverSeatbelt = false;
	Car.bPhoneInUse = true;
	Car.bWrongWay = true;
	Car.bJumpedSignal = true;
	const TArray<FName> All = L::Evaluate(Car);
	TestTrue(TEXT("seatbelt"), All.Contains(DabdabaOffences::NoSeatbelt));
	TestTrue(TEXT("phone"), All.Contains(DabdabaOffences::PhoneDriving));
	TestTrue(TEXT("wrong way"), All.Contains(DabdabaOffences::WrongWay));
	TestTrue(TEXT("red signal"), All.Contains(DabdabaOffences::RedSignal));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaTrafficDocumentOffenceTest, "Dabdaba.TrafficLaw.Detection.Documents", DabdabaLawTest::Flags)
bool FDabdabaTrafficDocumentOffenceTest::RunTest(const FString&)
{
	using L = FDabdabaTrafficLawRules;
	FDabdabaVehicleDocuments Papers;
	TestEqual(TEXT("unknown papers are never fined"), L::EvaluateDocuments(Papers, EDabdabaLicenceClass::Lmv, false, 0, true).Num(), 0);

	Papers.bKnown = true;
	Papers.bRegistered = true;
	Papers.bInsuranceRequired = true;
	Papers.bInsuranceValid = true;
	Papers.bPucRequired = true;
	Papers.bPucValid = true;
	Papers.FullLicences = {EDabdabaLicenceClass::Lmv};
	TestEqual(TEXT("everything in order"), L::EvaluateDocuments(Papers, EDabdabaLicenceClass::Lmv, false, 2, true).Num(), 0);
	TestTrue(TEXT("wrong class"), L::EvaluateDocuments(Papers, EDabdabaLicenceClass::Auto, false, 0, true).Contains(DabdabaOffences::LicenceClass));

	Papers.bInsuranceValid = false;
	Papers.bPucValid = false;
	Papers.bRegistered = false;
	const TArray<FName> Expired = L::EvaluateDocuments(Papers, EDabdabaLicenceClass::Lmv, false, 0, true);
	TestTrue(TEXT("insurance"), Expired.Contains(DabdabaOffences::NoInsurance));
	TestTrue(TEXT("PUC"), Expired.Contains(DabdabaOffences::NoPuc));
	TestTrue(TEXT("registration"), Expired.Contains(DabdabaOffences::NoRegistration));
	TestEqual(TEXT("a city vehicle has no owner's papers to fine"), L::EvaluateDocuments(Papers, EDabdabaLicenceClass::Lmv, false, 0, false).Num(), 0);

	Papers.FullLicences.Reset();
	TestTrue(TEXT("no licence"), L::EvaluateDocuments(Papers, EDabdabaLicenceClass::Lmv, false, 0, false).Contains(DabdabaOffences::NoLicence));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaTrafficCameraTest, "Dabdaba.TrafficLaw.Camera.View", DabdabaLawTest::Flags)
bool FDabdabaTrafficCameraTest::RunTest(const FString&)
{
	const FTransform Camera(FRotator::ZeroRotator, FVector::ZeroVector);
	TestTrue(TEXT("ahead"), ADabdabaTrafficCamera::IsInView(Camera, FVector(3000.0, 0.0, 0.0), 6000.0, 70.0));
	TestTrue(TEXT("just inside the edge"), ADabdabaTrafficCamera::IsInView(Camera, FRotator(0.0, 34.0, 0.0).Vector() * 3000.0, 6000.0, 70.0));
	TestFalse(TEXT("just outside the edge"), ADabdabaTrafficCamera::IsInView(Camera, FRotator(0.0, 36.0, 0.0).Vector() * 3000.0, 6000.0, 70.0));
	TestFalse(TEXT("too far"), ADabdabaTrafficCamera::IsInView(Camera, FVector(7000.0, 0.0, 0.0), 6000.0, 70.0));
	TestFalse(TEXT("behind"), ADabdabaTrafficCamera::IsInView(Camera, FVector(-3000.0, 0.0, 0.0), 6000.0, 70.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDabdabaTrafficFineGuardTest, "Dabdaba.TrafficLaw.Fine.OnlyWhatWasSeen", DabdabaLawTest::Flags)
bool FDabdabaTrafficFineGuardTest::RunTest(const FString&)
{
	DabdabaLawTest::FTestWorld Scene;
	ADabdabaCharacter* Character = Scene.SpawnCharacter(FVector::ZeroVector);
	UDabdabaTrafficLawSubsystem* TrafficLaw = Character->GetWorld()->GetSubsystem<UDabdabaTrafficLawSubsystem>();
	if (!TestNotNull(TEXT("traffic law runs on the server"), TrafficLaw))
	{
		return false;
	}
	TestFalse(TEXT("nobody can fine without duty, vehicle and sighting"), TrafficLaw->FineSeenOffence(Character, nullptr, DabdabaOffences::RedSignal));
	TestEqual(TEXT("nothing seen"), TrafficLaw->GetSeenOffences(nullptr).Num(), 0);
	bool bIssued = false;
	TrafficLaw->OnChallanIssued.AddLambda([&bIssued](ADabdabaCharacter*, FName, int64) { bIssued = true; });
	// No backend identity: nothing can be recorded, so nothing may be announced.
	TrafficLaw->IssueChallan(Character, DabdabaOffences::RedSignal, nullptr, DabdabaChallanEvidence::Camera);
	TestFalse(TEXT("no challan without a character id"), bIssued);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
