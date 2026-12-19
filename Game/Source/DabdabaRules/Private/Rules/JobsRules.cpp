// Copyright DABDABA. All rights reserved.

#include "Rules/JobsRules.h"

#include <algorithm>

namespace dabdaba::rules
{
	namespace
	{
		bool Contains(const std::vector<std::string>& List, const std::string& Value)
		{
			return std::find(List.begin(), List.end(), Value) != List.end();
		}
	}

	const char* JobGateReason(EJobGate Gate)
	{
		switch (Gate)
		{
		case EJobGate::Ok: return "ok";
		case EJobGate::LevelTooLow: return "level_too_low";
		case EJobGate::MissingLicence: return "missing_licence";
		case EJobGate::LicenceSuspended: return "licence_suspended";
		case EJobGate::MissingPermit: return "missing_permit";
		case EJobGate::StreetRepTooLow: return "street_rep_too_low";
		case EJobGate::CivicRepTooLow: return "civic_rep_too_low";
		case EJobGate::NeedsApplication: return "needs_application";
		case EJobGate::NeedsGuideLicence: return "guide_licence";
		}
		return "unknown";
	}

	EJobGate CheckJobGates(const FJobRequirements& Requirements, const FJobCandidate& Candidate)
	{
		if (Candidate.Level < Requirements.UnlockLevel)
		{
			return EJobGate::LevelTooLow;
		}
		if (!Requirements.Licence.empty())
		{
			if (!Contains(Candidate.Licences, Requirements.Licence))
			{
				return EJobGate::MissingLicence;
			}
			if (Candidate.bLicenceSuspended)
			{
				return EJobGate::LicenceSuspended;
			}
		}
		if (!Requirements.Permit.empty() && Candidate.bPermitsKnown && !Contains(Candidate.Permits, Requirements.Permit))
		{
			return EJobGate::MissingPermit;
		}
		if (Requirements.bHasStreetRepMin && Candidate.StreetRep < Requirements.StreetRepMin)
		{
			return EJobGate::StreetRepTooLow;
		}
		if (Requirements.bHasCivicRepMin && Candidate.CivicRep < Requirements.CivicRepMin)
		{
			return EJobGate::CivicRepTooLow;
		}
		if (Requirements.bApplication && (Requirements.Faction.empty() || Candidate.Faction != Requirements.Faction))
		{
			// An application job is open only to accepted members of its faction (faction_apply / faction_review).
			return EJobGate::NeedsApplication;
		}
		if (Requirements.bGuideLicence && !Candidate.bGuideLicence)
		{
			return EJobGate::NeedsGuideLicence;
		}
		return EJobGate::Ok;
	}

	const char* TaskCheckReason(ETaskCheck Check)
	{
		switch (Check)
		{
		case ETaskCheck::Ok: return "ok";
		case ETaskCheck::TooShort: return "too_short";
		case ETaskCheck::TooFast: return "implausible_speed";
		case ETaskCheck::Cooldown: return "cooldown";
		case ETaskCheck::Inconsistent: return "inconsistent";
		case ETaskCheck::PriceOutOfRange: return "price_out_of_range";
		case ETaskCheck::TooManySales: return "rate_limited";
		case ETaskCheck::UnknownItem: return "unknown_item";
		case ETaskCheck::BadScore: return "bad_score";
		}
		return "unknown";
	}

	ETaskCheck CheckTravelTask(const FTravelFacts& Facts, double MaxPlausibleKmh, double MinDistanceM, double SpeedToleranceFactor)
	{
		if (Facts.DistanceM < 0.0 || Facts.StraightLineM < 0.0 || Facts.DurationS <= 0.0 || Facts.MaxSpeedKmh < 0.0)
		{
			return ETaskCheck::Inconsistent;
		}
		if (Facts.DistanceM < MinDistanceM)
		{
			return ETaskCheck::TooShort;
		}
		// A straight line can never be longer than the path driven (1% slack for sampling).
		if (Facts.StraightLineM > Facts.DistanceM * 1.01 + 1.0)
		{
			return ETaskCheck::Inconsistent;
		}
		const double AverageKmh = Facts.DistanceM / Facts.DurationS * 3.6;
		if (AverageKmh > MaxPlausibleKmh || Facts.MaxSpeedKmh > MaxPlausibleKmh * SpeedToleranceFactor)
		{
			return ETaskCheck::TooFast;
		}
		return ETaskCheck::Ok;
	}

	bool IsCooldownElapsed(double LastTaskS, double NowS, double CooldownS)
	{
		return LastTaskS < 0.0 || NowS - LastTaskS >= CooldownS;
	}

	bool IsNightHour(int HourIst, int StartHour, int EndHour)
	{
		if (StartHour == EndHour)
		{
			return false;
		}
		if (StartHour < EndHour)
		{
			return HourIst >= StartHour && HourIst < EndHour;
		}
		return HourIst >= StartHour || HourIst < EndHour;
	}

	double MeterFare(const FMeterTariff& Tariff, double DistanceM, bool bNight)
	{
		const double Km = std::max(0.0, DistanceM) / 1000.0 * Tariff.DistanceMultiplier;
		double Fare = Tariff.BaseFare;
		if (Km > Tariff.BaseKm)
		{
			Fare += (Km - Tariff.BaseKm) * Tariff.PerKm;
		}
		if (bNight)
		{
			Fare *= 1.0 + Tariff.NightSurchargePercent / 100.0;
		}
		return Fare;
	}

	bool IsBargainPercentValid(double Percent, double MinPercent, double MaxPercent)
	{
		return Percent >= MinPercent && Percent <= MaxPercent;
	}

	double DeliveryTimerSeconds(double RouteM, double SecondsPerKm)
	{
		return std::ceil(std::max(0.0, RouteM) / 1000.0 * std::max(0.0, SecondsPerKm));
	}

	bool IsOnTime(double DurationS, double TimerS)
	{
		return DurationS <= TimerS;
	}

	ETaskCheck CheckSale(double PricePercent, double MinPricePercent, double MaxMarkupPercent, int SalesInLastMinute, int MaxSalesPerMinute)
	{
		if (PricePercent < MinPricePercent || PricePercent > 100.0 + MaxMarkupPercent)
		{
			return ETaskCheck::PriceOutOfRange;
		}
		if (MaxSalesPerMinute > 0 && SalesInLastMinute >= MaxSalesPerMinute)
		{
			return ETaskCheck::TooManySales;
		}
		return ETaskCheck::Ok;
	}

	double ScoreMinigameStep(double ExpectedS, double ActualS, double WindowS)
	{
		if (WindowS <= 0.0)
		{
			return 0.0;
		}
		const double Error = std::fabs(ActualS - ExpectedS);
		return Clamp(1.0 - Error / WindowS, 0.0, 1.0);
	}

	double MinigameScore(const std::vector<double>& StepScores)
	{
		if (StepScores.empty())
		{
			return 0.0;
		}
		double Sum = 0.0;
		for (double Score : StepScores)
		{
			Sum += Clamp(Score, 0.0, 1.0);
		}
		return Sum / static_cast<double>(StepScores.size());
	}

	bool IsSalaryEligible(double OnDutySeconds, double MinMinutesForSalary)
	{
		return OnDutySeconds >= MinMinutesForSalary * 60.0;
	}

	int CourierCaughtFirLevel(int CurrentLevel, int FirOnCaught)
	{
		return std::max(CurrentLevel, FirOnCaught);
	}

	std::string PascalToSnake(const std::string& Pascal)
	{
		std::string Out;
		Out.reserve(Pascal.size() + 4);
		for (std::size_t Index = 0; Index < Pascal.size(); ++Index)
		{
			const char C = Pascal[Index];
			const bool bUpper = C >= 'A' && C <= 'Z';
			const bool bDigit = C >= '0' && C <= '9';
			const bool bPrevDigit = Index > 0 && Pascal[Index - 1] >= '0' && Pascal[Index - 1] <= '9';
			if (Index > 0 && (bUpper || (bDigit && !bPrevDigit)))
			{
				Out.push_back('_');
			}
			Out.push_back(bUpper ? static_cast<char>(C - 'A' + 'a') : C);
		}
		return Out;
	}
}
