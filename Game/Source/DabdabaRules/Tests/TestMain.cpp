// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"

#include <cstring>

int main(int Argc, char** Argv)
{
	const char* Filter = Argc > 1 ? Argv[1] : nullptr;
	int Run = 0;
	int FailedTests = 0;
	for (const dabdaba::test::FTestCase& Test : dabdaba::test::Registry())
	{
		const std::string FullName = std::string(Test.Suite) + "." + Test.Name;
		if (Filter && std::strstr(FullName.c_str(), Filter) == nullptr)
		{
			continue;
		}
		const int FailuresBefore = dabdaba::test::FailureCount();
		Test.Body();
		++Run;
		const bool bPassed = dabdaba::test::FailureCount() == FailuresBefore;
		FailedTests += bPassed ? 0 : 1;
		std::printf("%s %s\n", bPassed ? "[ OK ]" : "[FAIL]", FullName.c_str());
	}
	std::printf("\n%d tests, %d failed, %d failed checks\n", Run, FailedTests, dabdaba::test::FailureCount());
	return FailedTests == 0 && Run > 0 ? 0 : 1;
}
