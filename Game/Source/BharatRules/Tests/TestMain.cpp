// Copyright [Working title]. All rights reserved.

#include "BharatTest.h"

#include <cstring>

int main(int Argc, char** Argv)
{
	const char* Filter = Argc > 1 ? Argv[1] : nullptr;
	int Run = 0;
	int FailedTests = 0;
	for (const bharat::test::FTestCase& Test : bharat::test::Registry())
	{
		const std::string FullName = std::string(Test.Suite) + "." + Test.Name;
		if (Filter && std::strstr(FullName.c_str(), Filter) == nullptr)
		{
			continue;
		}
		const int FailuresBefore = bharat::test::FailureCount();
		Test.Body();
		++Run;
		const bool bPassed = bharat::test::FailureCount() == FailuresBefore;
		FailedTests += bPassed ? 0 : 1;
		std::printf("%s %s\n", bPassed ? "[ OK ]" : "[FAIL]", FullName.c_str());
	}
	std::printf("\n%d tests, %d failed, %d failed checks\n", Run, FailedTests, bharat::test::FailureCount());
	return FailedTests == 0 && Run > 0 ? 0 : 1;
}
