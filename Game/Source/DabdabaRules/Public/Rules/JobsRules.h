// Copyright DABDABA. All rights reserved.
//
// Job gates and task-fact checks (docs/01_Game_design.md "Jobs", jobs.json, DECISIONS.md D-025, D-026).
// These mirror the backend's checks so the game can explain a refusal before it calls srv_job_task and never sends an
// implausible task; Nakama still decides and pays (docs/dev/CONTRACTS.md section 3).

#pragma once

#include "Rules/RulesCommon.h"

#include <string>
#include <vector>

namespace dabdaba::rules
{
	/** jobs.json "requires" plus the unlock level. Empty strings mean "no requirement". */
	struct FJobRequirements
	{
		int UnlockLevel = 1;
		std::string Licence;
		std::string Permit;
		bool bApplication = false;
		std::string Faction;
		bool bHasStreetRepMin = false;
		int StreetRepMin = 0;
		bool bHasCivicRepMin = false;
		int CivicRepMin = 0;
		bool bGuideLicence = false;
	};

	struct FJobCandidate
	{
		int Level = 1;
		std::vector<std::string> Licences;
		bool bLicenceSuspended = false;
		/** Permits the caller knows the player holds; when bPermitsKnown is false the permit is left to the backend. */
		std::vector<std::string> Permits;
		bool bPermitsKnown = false;
		int StreetRep = 0;
		int CivicRep = 0;
		/** Faction id the player is a member of ("police", "bichhoo_company", ...), empty for none. */
		std::string Faction;
		/** Holds a guide licence for at least one heritage site. Which site counts is checked when a tour starts. */
		bool bGuideLicence = false;
	};

	enum class EJobGate : int
	{
		Ok,
		LevelTooLow,
		MissingLicence,
		LicenceSuspended,
		MissingPermit,
		StreetRepTooLow,
		CivicRepTooLow,
		NeedsApplication,
		NeedsGuideLicence
	};

	/** Stable reason id, matching the backend's job_list "reason" strings. */
	const char* JobGateReason(EJobGate Gate);

	EJobGate CheckJobGates(const FJobRequirements& Requirements, const FJobCandidate& Candidate);

	// ---------------------------------------------------------------- Task facts

	enum class ETaskCheck : int
	{
		Ok,
		TooShort,
		TooFast,
		Cooldown,
		Inconsistent,
		PriceOutOfRange,
		TooManySales,
		UnknownItem,
		BadScore
	};

	const char* TaskCheckReason(ETaskCheck Check);

	struct FTravelFacts
	{
		double DistanceM = 0.0;
		double StraightLineM = 0.0;
		double DurationS = 0.0;
		double MaxSpeedKmh = 0.0;
	};

	/**
	 * Travel task plausibility: at least MinDistanceM driven, an average and a peak speed within MaxPlausibleKmh (the
	 * peak gets SpeedToleranceFactor for sampling noise), and a straight line no longer than the distance driven.
	 */
	ETaskCheck CheckTravelTask(const FTravelFacts& Facts, double MaxPlausibleKmh, double MinDistanceM, double SpeedToleranceFactor = 1.15);

	bool IsCooldownElapsed(double LastTaskS, double NowS, double CooldownS);

	struct FMeterTariff
	{
		double BaseFare = 26.0;
		double BaseKm = 1.5;
		double PerKm = 17.14;
		double DistanceMultiplier = 4.0;
		double NightSurchargePercent = 25.0;
		int NightStartHourIst = 0;
		int NightEndHourIst = 5;
	};

	/** True between the night hours (start inclusive, end exclusive), wrapping past midnight. */
	bool IsNightHour(int HourIst, int StartHour, int EndHour);

	/** Meter reading shown on the auto's meter (D-025). Display only: Nakama computes the pay. */
	double MeterFare(const FMeterTariff& Tariff, double DistanceM, bool bNight);

	bool IsBargainPercentValid(double Percent, double MinPercent, double MaxPercent);

	/** Delivery timer: whole seconds for the route length in km. */
	double DeliveryTimerSeconds(double RouteM, double SecondsPerKm);

	bool IsOnTime(double DurationS, double TimerS);

	/** Vendor sale: the asked price as a percent of the list price must be within [min_price, 100 + max_markup]. */
	ETaskCheck CheckSale(double PricePercent, double MinPricePercent, double MaxMarkupPercent, int SalesInLastMinute, int MaxSalesPerMinute);

	/** Mechanic mini-game: 1 for a perfect press, falling linearly to 0 at the edge of the window. */
	double ScoreMinigameStep(double ExpectedS, double ActualS, double WindowS);

	/** Mean of step scores, 0 when there are none. */
	double MinigameScore(const std::vector<double>& StepScores);

	/** Police salary is paid only for shifts of at least min_minutes_for_salary on duty. */
	bool IsSalaryEligible(double OnDutySeconds, double MinMinutesForSalary);

	/** Courier caught with a package: the FIR level becomes at least fir_on_caught. */
	int CourierCaughtFirLevel(int CurrentLevel, int FirOnCaught);

	/** Converts a PascalCase name ("BodyPanel") to the snake_case id used in the tables ("body_panel"). */
	std::string PascalToSnake(const std::string& Pascal);
}
