// Copyright [Working title]. All rights reserved.

#include "BharatTest.h"
#include "Rules/RulesCommon.h"

using namespace bharat::rules;

BHARAT_TEST(RulesCommon, RoundHalfAwayFromZero)
{
	BHARAT_CHECK_EQ(RoundRupees(104.21), 104);
	BHARAT_CHECK_EQ(RoundRupees(104.5), 105);
	BHARAT_CHECK_EQ(RoundRupees(-2.5), -3);
	BHARAT_CHECK_EQ(PercentOf(1000, 5), 50);
	BHARAT_CHECK_EQ(PercentOf(999, 5), 50);
}
