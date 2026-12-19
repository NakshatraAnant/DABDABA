// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/RulesCommon.h"

using namespace dabdaba::rules;

DABDABA_TEST(RulesCommon, RoundHalfAwayFromZero)
{
	DABDABA_CHECK_EQ(RoundRupees(104.21), 104);
	DABDABA_CHECK_EQ(RoundRupees(104.5), 105);
	DABDABA_CHECK_EQ(RoundRupees(-2.5), -3);
	DABDABA_CHECK_EQ(PercentOf(1000, 5), 50);
	DABDABA_CHECK_EQ(PercentOf(999, 5), 50);
}
