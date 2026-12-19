// Copyright DABDABA. All rights reserved.
//
// Minimal native test framework for DabdabaRules (no external dependency, no Unreal). Each test file uses
// DABDABA_TEST(Suite, Name) { ... } with DABDABA_CHECK / DABDABA_CHECK_EQ / DABDABA_CHECK_NEAR.

#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace dabdaba::test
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

#define DABDABA_TEST_CONCAT_INNER(A, B) A##B
#define DABDABA_TEST_CONCAT(A, B) DABDABA_TEST_CONCAT_INNER(A, B)

#define DABDABA_TEST(Suite, Name) \
	static void DABDABA_TEST_CONCAT(DabdabaTest_##Suite##_##Name, _Body)(); \
	static ::dabdaba::test::FRegistrar DABDABA_TEST_CONCAT(DabdabaTest_##Suite##_##Name, _Reg)(#Suite, #Name, &DABDABA_TEST_CONCAT(DabdabaTest_##Suite##_##Name, _Body)); \
	static void DABDABA_TEST_CONCAT(DabdabaTest_##Suite##_##Name, _Body)()

#define DABDABA_CHECK(Expr) \
	do { if (!(Expr)) { ::dabdaba::test::ReportFailure(__FILE__, __LINE__, "CHECK(" #Expr ")"); } } while (0)

#define DABDABA_CHECK_EQ(Actual, Expected) \
	::dabdaba::test::CheckEqual((Actual), (Expected), #Actual, #Expected, __FILE__, __LINE__)

#define DABDABA_CHECK_NEAR(Actual, Expected, Tolerance) \
	::dabdaba::test::CheckNear(static_cast<double>(Actual), static_cast<double>(Expected), static_cast<double>(Tolerance), #Actual, __FILE__, __LINE__)
