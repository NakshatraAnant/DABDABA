// Copyright [Working title]. All rights reserved.
//
// Shared helpers for the engine-free rules library. Nothing in Public/Rules or Private/Rules may include an
// Unreal header: these files are also compiled natively by Tests/ (DECISIONS.md D-003).

#pragma once

#include <cmath>
#include <cstdint>

namespace bharat::rules
{
	/** Whole rupees of in-game Cash (DECISIONS.md D-007). */
	using Rupees = std::int64_t;

	/** Whole units of Gold, the premium currency. Never converts to Cash. */
	using Gold = std::int64_t;

	/** Rounds a non-negative or negative amount half away from zero, the way a shop till rounds paise. */
	inline Rupees RoundRupees(double Amount)
	{
		return static_cast<Rupees>(Amount >= 0.0 ? std::floor(Amount + 0.5) : -std::floor(-Amount + 0.5));
	}

	template <typename T>
	constexpr T Clamp(T Value, T Min, T Max)
	{
		return Value < Min ? Min : (Value > Max ? Max : Value);
	}

	/** Percent helper that keeps integer money exact: Amount * Percent / 100, rounded half up. */
	inline Rupees PercentOf(Rupees Amount, double Percent)
	{
		return RoundRupees(static_cast<double>(Amount) * Percent / 100.0);
	}
}
