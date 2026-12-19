// Copyright DABDABA. All rights reserved.

#include "Core/DabdabaTimeSubsystem.h"

#include "Core/DabdabaLog.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DateTime.h"
#include "Rules/GameClock.h"

#define LOCTEXT_NAMESPACE "DabdabaTime"

int64 UDabdabaTimeSubsystem::GetServerUnixSeconds() const
{
	if (DebugUnixSeconds != 0)
	{
		return DebugUnixSeconds;
	}
	return FDateTime::UtcNow().ToUnixTimestamp() + static_cast<int64>(ServerClockOffsetSeconds);
}

FDabdabaGameTime UDabdabaTimeSubsystem::ToGameTime(int64 UnixSecondsUtc)
{
	const dabdaba::rules::FGameTime Rules = dabdaba::rules::ComputeGameTime(UnixSecondsUtc);
	FDabdabaGameTime Out;
	Out.Year = Rules.Year;
	Out.Month = Rules.Month;
	Out.Day = Rules.Day;
	Out.Weekday = Rules.Weekday;
	Out.Hour = Rules.Hour;
	Out.Minute = Rules.Minute;
	Out.DayFraction = static_cast<float>(Rules.DayFraction);
	Out.GameDayIndex = Rules.GameDayIndex;
	Out.Season = static_cast<EDabdabaSeason>(dabdaba::rules::SeasonForMonth(Rules.Month));
	return Out;
}

FDabdabaGameTime UDabdabaTimeSubsystem::GetGameTime() const
{
	return ToGameTime(GetServerUnixSeconds());
}

bool UDabdabaTimeSubsystem::IsNight() const
{
	const FDabdabaGameTime Time = GetGameTime();
	return Time.Hour >= 19 || Time.Hour < 6;
}

FText UDabdabaTimeSubsystem::GetHudDateTimeText() const
{
	static const FText Weekdays[] = {
		LOCTEXT("Mon", "Mon"), LOCTEXT("Tue", "Tue"), LOCTEXT("Wed", "Wed"), LOCTEXT("Thu", "Thu"),
		LOCTEXT("Fri", "Fri"), LOCTEXT("Sat", "Sat"), LOCTEXT("Sun", "Sun")};
	static const FText Months[] = {
		LOCTEXT("Jan", "Jan"), LOCTEXT("Feb", "Feb"), LOCTEXT("Mar", "Mar"), LOCTEXT("Apr", "Apr"),
		LOCTEXT("May", "May"), LOCTEXT("Jun", "Jun"), LOCTEXT("Jul", "Jul"), LOCTEXT("Aug", "Aug"),
		LOCTEXT("Sep", "Sep"), LOCTEXT("Oct", "Oct"), LOCTEXT("Nov", "Nov"), LOCTEXT("Dec", "Dec")};

	const FDabdabaGameTime Time = GetGameTime();
	const int32 Hour12 = Time.Hour % 12 == 0 ? 12 : Time.Hour % 12;
	const FText AmPm = Time.Hour < 12 ? LOCTEXT("AM", "AM") : LOCTEXT("PM", "PM");
	return FText::Format(LOCTEXT("HudDateTime", "{0} {1} {2} · {3}:{4} {5}"),
		Weekdays[FMath::Clamp(Time.Weekday, 0, 6)], FText::AsNumber(Time.Day), Months[FMath::Clamp(Time.Month - 1, 0, 11)],
		FText::AsNumber(Hour12), FText::FromString(FString::Printf(TEXT("%02d"), Time.Minute)), AmPm);
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaTimeSetCommand(
	TEXT("Dabdaba.Time.Set"),
	TEXT("Dabdaba.Time.Set <unix seconds UTC | 0>: freezes the game clock at a real timestamp (0 returns to the live clock)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UDabdabaTimeSubsystem* Time = World ? World->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr)
		{
			Time->SetDebugUnixSeconds(Args.Num() > 0 ? FCString::Atoi64(*Args[0]) : 0);
			const FDabdabaGameTime Now = Time->GetGameTime();
			UE_LOG(LogDabdabaCore, Display, TEXT("Game time %04d-%02d-%02d %02d:%02d (day %lld)"), Now.Year, Now.Month, Now.Day, Now.Hour, Now.Minute, Now.GameDayIndex);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
