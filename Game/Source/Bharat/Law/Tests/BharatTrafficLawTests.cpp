// Copyright [Working title]. All rights reserved.

#include "Law/Tests/BharatLawTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Law/BharatTrafficCamera.h"
#include "Law/BharatTrafficLawSubsystem.h"
#include "Law/BharatTrafficLawTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatTrafficOffenceTest, "Bharat.TrafficLaw.Detection.OnTheRoad", BharatLawTest::Flags)
bool FBharatTrafficOffenceTest::RunTest(const FString&)
{
	using L = FBharatTrafficLawRules;
	FBharatTrafficObservation Bike;
	Bike.Class = EBharatVehicleClass::TwoWheeler;
	Bike.SpeedKmh = 40.f;
	Bike.bHelmetRequired = true;
	TestEqual(TEXT("a careful rider commits nothing"), L::Evaluate(Bike).Num(), 0);

	Bike.bDriverHelmet = false;
	TestTrue(TEXT("no helmet"), L::Evaluate(Bike).Contains(BharatOffences::NoHelmet));
	Bike.SpeedKmh = 0.f;
	TestEqual(TEXT("sitting still without a helmet is fine"), L::Evaluate(Bike).Num(), 0);

	Bike.SpeedKmh = 40.f;
	Bike.bDriverHelmet = true;
	Bike.Occupants = 3;
	Bike.bPillionsHelmet = false;
	TestTrue(TEXT("triple riding"), L::Evaluate(Bike).Contains(BharatOffences::TripleRiding));
	TestTrue(TEXT("pillion without a helmet"), L::Evaluate(Bike).Contains(BharatOffences::PillionNoHelmet));

	FBharatTrafficObservation Car;
	Car.bSeatbeltFitted = true;
	Car.SpeedKmh = 54.f;
	Car.SecondsOverLimit = 10.f;
	TestFalse(TEXT("inside the tolerance"), L::Evaluate(Car).Contains(BharatOffences::Overspeed));
	Car.SpeedKmh = 70.f;
	Car.SecondsOverLimit = 0.5f;
	TestFalse(TEXT("a moment over the limit is not enough"), L::Evaluate(Car).Contains(BharatOffences::Overspeed));
	Car.SecondsOverLimit = 3.f;
	TestTrue(TEXT("speeding"), L::Evaluate(Car).Contains(BharatOffences::Overspeed));
	Car.bDriverSeatbelt = false;
	Car.bPhoneInUse = true;
	Car.bWrongWay = true;
	Car.bJumpedSignal = true;
	const TArray<FName> All = L::Evaluate(Car);
	TestTrue(TEXT("seatbelt"), All.Contains(BharatOffences::NoSeatbelt));
	TestTrue(TEXT("phone"), All.Contains(BharatOffences::PhoneDriving));
	TestTrue(TEXT("wrong way"), All.Contains(BharatOffences::WrongWay));
	TestTrue(TEXT("red signal"), All.Contains(BharatOffences::RedSignal));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatTrafficDocumentOffenceTest, "Bharat.TrafficLaw.Detection.Documents", BharatLawTest::Flags)
bool FBharatTrafficDocumentOffenceTest::RunTest(const FString&)
{
	using L = FBharatTrafficLawRules;
	FBharatVehicleDocuments Papers;
	TestEqual(TEXT("unknown papers are never fined"), L::EvaluateDocuments(Papers, EBharatLicenceClass::Lmv, false, 0, true).Num(), 0);

	Papers.bKnown = true;
	Papers.bRegistered = true;
	Papers.bInsuranceRequired = true;
	Papers.bInsuranceValid = true;
	Papers.bPucRequired = true;
	Papers.bPucValid = true;
	Papers.FullLicences = {EBharatLicenceClass::Lmv};
	TestEqual(TEXT("everything in order"), L::EvaluateDocuments(Papers, EBharatLicenceClass::Lmv, false, 2, true).Num(), 0);
	TestTrue(TEXT("wrong class"), L::EvaluateDocuments(Papers, EBharatLicenceClass::Auto, false, 0, true).Contains(BharatOffences::LicenceClass));

	Papers.bInsuranceValid = false;
	Papers.bPucValid = false;
	Papers.bRegistered = false;
	const TArray<FName> Expired = L::EvaluateDocuments(Papers, EBharatLicenceClass::Lmv, false, 0, true);
	TestTrue(TEXT("insurance"), Expired.Contains(BharatOffences::NoInsurance));
	TestTrue(TEXT("PUC"), Expired.Contains(BharatOffences::NoPuc));
	TestTrue(TEXT("registration"), Expired.Contains(BharatOffences::NoRegistration));
	TestEqual(TEXT("a city vehicle has no owner's papers to fine"), L::EvaluateDocuments(Papers, EBharatLicenceClass::Lmv, false, 0, false).Num(), 0);

	Papers.FullLicences.Reset();
	TestTrue(TEXT("no licence"), L::EvaluateDocuments(Papers, EBharatLicenceClass::Lmv, false, 0, false).Contains(BharatOffences::NoLicence));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatTrafficCameraTest, "Bharat.TrafficLaw.Camera.View", BharatLawTest::Flags)
bool FBharatTrafficCameraTest::RunTest(const FString&)
{
	const FTransform Camera(FRotator::ZeroRotator, FVector::ZeroVector);
	TestTrue(TEXT("ahead"), ABharatTrafficCamera::IsInView(Camera, FVector(3000.0, 0.0, 0.0), 6000.0, 70.0));
	TestTrue(TEXT("just inside the edge"), ABharatTrafficCamera::IsInView(Camera, FRotator(0.0, 34.0, 0.0).Vector() * 3000.0, 6000.0, 70.0));
	TestFalse(TEXT("just outside the edge"), ABharatTrafficCamera::IsInView(Camera, FRotator(0.0, 36.0, 0.0).Vector() * 3000.0, 6000.0, 70.0));
	TestFalse(TEXT("too far"), ABharatTrafficCamera::IsInView(Camera, FVector(7000.0, 0.0, 0.0), 6000.0, 70.0));
	TestFalse(TEXT("behind"), ABharatTrafficCamera::IsInView(Camera, FVector(-3000.0, 0.0, 0.0), 6000.0, 70.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBharatTrafficFineGuardTest, "Bharat.TrafficLaw.Fine.OnlyWhatWasSeen", BharatLawTest::Flags)
bool FBharatTrafficFineGuardTest::RunTest(const FString&)
{
	BharatLawTest::FTestWorld Scene;
	ABharatCharacter* Character = Scene.SpawnCharacter(FVector::ZeroVector);
	UBharatTrafficLawSubsystem* TrafficLaw = Character->GetWorld()->GetSubsystem<UBharatTrafficLawSubsystem>();
	if (!TestNotNull(TEXT("traffic law runs on the server"), TrafficLaw))
	{
		return false;
	}
	TestFalse(TEXT("nobody can fine without duty, vehicle and sighting"), TrafficLaw->FineSeenOffence(Character, nullptr, BharatOffences::RedSignal));
	TestEqual(TEXT("nothing seen"), TrafficLaw->GetSeenOffences(nullptr).Num(), 0);
	bool bIssued = false;
	TrafficLaw->OnChallanIssued.AddLambda([&bIssued](ABharatCharacter*, FName, int64) { bIssued = true; });
	// No backend identity: nothing can be recorded, so nothing may be announced.
	TrafficLaw->IssueChallan(Character, BharatOffences::RedSignal, nullptr, BharatChallanEvidence::Camera);
	TestFalse(TEXT("no challan without a character id"), bIssued);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
