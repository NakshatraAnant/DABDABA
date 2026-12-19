// Copyright DABDABA. All rights reserved.
//
// Numbers mirror data/tables/jobs.json.

#include "DabdabaTest.h"
#include "Rules/JobsRules.h"

using namespace dabdaba::rules;

DABDABA_TEST(JobsRules, Gates)
{
	FJobRequirements Auto;
	Auto.UnlockLevel = 1;
	Auto.Licence = "auto";
	FJobCandidate Newbie;
	DABDABA_CHECK(CheckJobGates(Auto, Newbie) == EJobGate::MissingLicence);
	Newbie.Licences = {"auto"};
	DABDABA_CHECK(CheckJobGates(Auto, Newbie) == EJobGate::Ok);
	Newbie.bLicenceSuspended = true;
	DABDABA_CHECK(CheckJobGates(Auto, Newbie) == EJobGate::LicenceSuspended);

	FJobRequirements Vendor;
	Vendor.UnlockLevel = 2;
	Vendor.Permit = "doc_vendor_permit";
	FJobCandidate Level1;
	DABDABA_CHECK(CheckJobGates(Vendor, Level1) == EJobGate::LevelTooLow);
	FJobCandidate Level2;
	Level2.Level = 2;
	// Unknown permits are left to the backend.
	DABDABA_CHECK(CheckJobGates(Vendor, Level2) == EJobGate::Ok);
	Level2.bPermitsKnown = true;
	DABDABA_CHECK(CheckJobGates(Vendor, Level2) == EJobGate::MissingPermit);
	Level2.Permits = {"doc_vendor_permit"};
	DABDABA_CHECK(CheckJobGates(Vendor, Level2) == EJobGate::Ok);

	FJobRequirements Police;
	Police.UnlockLevel = 5;
	Police.bApplication = true;
	Police.Faction = "police";
	Police.bHasCivicRepMin = true;
	Police.CivicRepMin = 0;
	FJobCandidate Applicant;
	Applicant.Level = 5;
	DABDABA_CHECK(CheckJobGates(Police, Applicant) == EJobGate::NeedsApplication);
	Applicant.CivicRep = -1;
	DABDABA_CHECK(CheckJobGates(Police, Applicant) == EJobGate::CivicRepTooLow);
	Applicant.CivicRep = 0;
	Applicant.Faction = "police";
	DABDABA_CHECK(CheckJobGates(Police, Applicant) == EJobGate::Ok);

	FJobRequirements Guide;
	Guide.bGuideLicence = true;
	FJobCandidate Visitor;
	DABDABA_CHECK(CheckJobGates(Guide, Visitor) == EJobGate::NeedsGuideLicence);
	Visitor.bGuideLicence = true;
	DABDABA_CHECK(CheckJobGates(Guide, Visitor) == EJobGate::Ok);

	FJobRequirements Courier;
	Courier.UnlockLevel = 5;
	Courier.bHasStreetRepMin = true;
	Courier.StreetRepMin = 10;
	FJobCandidate Street;
	Street.Level = 5;
	Street.StreetRep = 9;
	DABDABA_CHECK(CheckJobGates(Courier, Street) == EJobGate::StreetRepTooLow);
	Street.StreetRep = 10;
	DABDABA_CHECK(CheckJobGates(Courier, Street) == EJobGate::Ok);
	DABDABA_CHECK_EQ(std::string(JobGateReason(EJobGate::StreetRepTooLow)), std::string("street_rep_too_low"));
}

DABDABA_TEST(JobsRules, TravelFactsPlausibility)
{
	// Auto: max 75 km/h, at least 150 m.
	FTravelFacts Fare{1200.0, 900.0, 120.0, 48.0};
	DABDABA_CHECK(CheckTravelTask(Fare, 75, 150) == ETaskCheck::Ok);
	FTravelFacts Short{100.0, 90.0, 30.0, 20.0};
	DABDABA_CHECK(CheckTravelTask(Short, 75, 150) == ETaskCheck::TooShort);
	// 2 km in 60 s is 120 km/h on average: a teleport or speed hack.
	FTravelFacts Teleport{2000.0, 1900.0, 60.0, 70.0};
	DABDABA_CHECK(CheckTravelTask(Teleport, 75, 150) == ETaskCheck::TooFast);
	FTravelFacts Peak{1200.0, 900.0, 120.0, 90.0};
	DABDABA_CHECK(CheckTravelTask(Peak, 75, 150) == ETaskCheck::TooFast);
	FTravelFacts Impossible{500.0, 900.0, 120.0, 40.0};
	DABDABA_CHECK(CheckTravelTask(Impossible, 75, 150) == ETaskCheck::Inconsistent);
	FTravelFacts Zero{500.0, 400.0, 0.0, 40.0};
	DABDABA_CHECK(CheckTravelTask(Zero, 75, 150) == ETaskCheck::Inconsistent);

	DABDABA_CHECK(IsCooldownElapsed(-1, 0, 20));
	DABDABA_CHECK(!IsCooldownElapsed(100, 119, 20));
	DABDABA_CHECK(IsCooldownElapsed(100, 120, 20));
}

DABDABA_TEST(JobsRules, MeterAndBargain)
{
	const FMeterTariff Tariff;
	// 250 m of game distance is 1 km metered: the minimum fare.
	DABDABA_CHECK_NEAR(MeterFare(Tariff, 250, false), 26.0, 1e-9);
	// 1 km of game distance is 4 km metered: 26 + 2.5 x 17.14.
	DABDABA_CHECK_NEAR(MeterFare(Tariff, 1000, false), 26.0 + 2.5 * 17.14, 1e-9);
	DABDABA_CHECK_NEAR(MeterFare(Tariff, 1000, true), (26.0 + 2.5 * 17.14) * 1.25, 1e-9);
	DABDABA_CHECK(IsNightHour(0, 0, 5));
	DABDABA_CHECK(IsNightHour(4, 0, 5));
	DABDABA_CHECK(!IsNightHour(5, 0, 5));
	DABDABA_CHECK(IsNightHour(23, 22, 5));
	DABDABA_CHECK(!IsNightHour(12, 22, 5));
	DABDABA_CHECK(IsBargainPercentValid(-30, -30, 30));
	DABDABA_CHECK(!IsBargainPercentValid(31, -30, 30));
}

DABDABA_TEST(JobsRules, DeliveryTimer)
{
	DABDABA_CHECK_NEAR(DeliveryTimerSeconds(1500, 240), 360.0, 1e-9);
	DABDABA_CHECK_NEAR(DeliveryTimerSeconds(1001, 240), 241.0, 1e-9);
	DABDABA_CHECK(IsOnTime(360, 360));
	DABDABA_CHECK(!IsOnTime(361, 360));
}

DABDABA_TEST(JobsRules, VendorSales)
{
	// min_price_percent 60, max_markup_percent 50, max_sales_per_minute 10.
	DABDABA_CHECK(CheckSale(100, 60, 50, 0, 10) == ETaskCheck::Ok);
	DABDABA_CHECK(CheckSale(150, 60, 50, 0, 10) == ETaskCheck::Ok);
	DABDABA_CHECK(CheckSale(151, 60, 50, 0, 10) == ETaskCheck::PriceOutOfRange);
	DABDABA_CHECK(CheckSale(59, 60, 50, 0, 10) == ETaskCheck::PriceOutOfRange);
	DABDABA_CHECK(CheckSale(100, 60, 50, 10, 10) == ETaskCheck::TooManySales);
}

DABDABA_TEST(JobsRules, MechanicMinigameAndPolice)
{
	DABDABA_CHECK_NEAR(ScoreMinigameStep(1.0, 1.0, 0.3), 1.0, 1e-9);
	DABDABA_CHECK_NEAR(ScoreMinigameStep(1.0, 1.15, 0.3), 0.5, 1e-9);
	DABDABA_CHECK_NEAR(ScoreMinigameStep(1.0, 0.5, 0.3), 0.0, 1e-9);
	DABDABA_CHECK_NEAR(MinigameScore({1.0, 0.5, 0.0}), 0.5, 1e-9);
	DABDABA_CHECK_NEAR(MinigameScore({}), 0.0, 0);
	DABDABA_CHECK(IsSalaryEligible(15 * 60, 15));
	DABDABA_CHECK(!IsSalaryEligible(15 * 60 - 1, 15));
	DABDABA_CHECK_EQ(CourierCaughtFirLevel(0, 2), 2);
	DABDABA_CHECK_EQ(CourierCaughtFirLevel(3, 2), 3);
	DABDABA_CHECK_EQ(PascalToSnake("BodyPanel"), std::string("body_panel"));
	DABDABA_CHECK_EQ(PascalToSnake("FullService"), std::string("full_service"));
	DABDABA_CHECK_EQ(PascalToSnake("Tune"), std::string("tune"));
}
