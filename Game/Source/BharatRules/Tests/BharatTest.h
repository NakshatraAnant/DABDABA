// Copyright [Working title]. All rights reserved.
//
// Minimal native test framework for BharatRules (no external dependency, no Unreal). Each test file uses
// BHARAT_TEST(Suite, Name) { ... } with BHARAT_CHECK / BHARAT_CHECK_EQ / BHARAT_CHECK_NEAR.

#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace bharat::test
{
	struct FTestCase
	{
		const char* Suite;
		const char* Name;
		std::function<void()> Body;
	};

	inline std::vector<FTestCase>& Registry()
	{
		static std::vector<FTestCase> Tests;
		return Tests;
	}

	inline int& FailureCount()
	{
		static int Failures = 0;
		return Failures;
	}

	struct FRegistrar
	{
		FRegistrar(const char* Suite, const char* Name, std::function<void()> Body)
		{
			Registry().push_back({Suite, Name, std::move(Body)});
		}
	};

	inline void ReportFailure(const char* File, int Line, const std::string& Message)
	{
		++FailureCount();
		std::fprintf(stderr, "  FAIL %s:%d: %s\n", File, Line, Message.c_str());
	}

	template <typename A, typename B>
	void CheckEqual(const A& Actual, const B& Expected, const char* ActualText, const char* ExpectedText, const char* File, int Line)
	{
		if (!(Actual == Expected))
		{
			std::ostringstream Stream;
			Stream << ActualText << " == " << ExpectedText << " (got " << Actual << ", expected " << Expected << ")";
			ReportFailure(File, Line, Stream.str());
		}
	}

	inline void CheckNear(double Actual, double Expected, double Tolerance, const char* ActualText, const char* File, int Line)
	{
		if (std::fabs(Actual - Expected) > Tolerance)
		{
			std::ostringstream Stream;
			Stream << ActualText << " ~= " << Expected << " +/- " << Tolerance << " (got " << Actual << ")";
			ReportFailure(File, Line, Stream.str());
		}
	}
}

#define BHARAT_TEST_CONCAT_INNER(A, B) A##B
#define BHARAT_TEST_CONCAT(A, B) BHARAT_TEST_CONCAT_INNER(A, B)

#define BHARAT_TEST(Suite, Name) \
	static void BHARAT_TEST_CONCAT(BharatTest_##Suite##_##Name, _Body)(); \
	static ::bharat::test::FRegistrar BHARAT_TEST_CONCAT(BharatTest_##Suite##_##Name, _Reg)(#Suite, #Name, &BHARAT_TEST_CONCAT(BharatTest_##Suite##_##Name, _Body)); \
	static void BHARAT_TEST_CONCAT(BharatTest_##Suite##_##Name, _Body)()

#define BHARAT_CHECK(Expr) \
	do { if (!(Expr)) { ::bharat::test::ReportFailure(__FILE__, __LINE__, "CHECK(" #Expr ")"); } } while (0)

#define BHARAT_CHECK_EQ(Actual, Expected) \
	::bharat::test::CheckEqual((Actual), (Expected), #Actual, #Expected, __FILE__, __LINE__)

#define BHARAT_CHECK_NEAR(Actual, Expected, Tolerance) \
	::bharat::test::CheckNear(static_cast<double>(Actual), static_cast<double>(Expected), static_cast<double>(Tolerance), #Actual, __FILE__, __LINE__)
