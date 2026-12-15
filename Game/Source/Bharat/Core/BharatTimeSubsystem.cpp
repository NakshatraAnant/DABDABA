// Copyright [Working title]. All rights reserved.

#include "Core/BharatTimeSubsystem.h"

#include "Core/BharatLog.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DateTime.h"
#include "Rules/GameClock.h"

#define LOCTEXT_NAMESPACE "BharatTime"

int64 UBharatTimeSubsystem::GetServerUnixSeconds() const
{
	if (DebugUnixSeconds != 0)
	{
		return DebugUnixSeconds;
	}
	return FDateTime::UtcNow().ToUnixTimestamp() + static_cast<int64>(ServerClockOffsetSeconds);
}

FBharatGameTime UBharatTimeSubsystem::ToGameTime(int64 UnixSecondsUtc)
{
	const bharat::rules::FGameTime Rules = bharat::rules::ComputeGameTime(UnixSecondsUtc);
	FBharatGameTime Out;
	Out.Year = Rules.Year;
	Out.Month = Rules.Month;
	Out.Day = Rules.Day;
	Out.Weekday = Rules.Weekday;
	Out.Hour = Rules.Hour;
	Out.Minute = Rules.Minute;
	Out.DayFraction = static_cast<float>(Rules.DayFraction);
	Out.GameDayIndex = Rules.GameDayIndex;
	Out.Season = static_cast<EBharatSeason>(bharat::rules::SeasonForMonth(Rules.Month));
	return Out;
}

FBharatGameTime UBharatTimeSubsystem::GetGameTime() const
{
	return ToGameTime(GetServerUnixSeconds());
}

bool UBharatTimeSubsystem::IsNight() const
{
	const FBharatGameTime Time = GetGameTime();
	return Time.Hour >= 19 || Time.Hour < 6;
}

FText UBharatTimeSubsystem::GetHudDateTimeText() const
{
	static const FText Weekdays[] = {
		LOCTEXT("Mon", "Mon"), LOCTEXT("Tue", "Tue"), LOCTEXT("Wed", "Wed"), LOCTEXT("Thu", "Thu"),
		LOCTEXT("Fri", "Fri"), LOCTEXT("Sat", "Sat"), LOCTEXT("Sun", "Sun")};
	static const FText Months[] = {
		LOCTEXT("Jan", "Jan"), LOCTEXT("Feb", "Feb"), LOCTEXT("Mar", "Mar"), LOCTEXT("Apr", "Apr"),
		LOCTEXT("May", "May"), LOCTEXT("Jun", "Jun"), LOCTEXT("Jul", "Jul"), LOCTEXT("Aug", "Aug"),
		LOCTEXT("Sep", "Sep"), LOCTEXT("Oct", "Oct"), LOCTEXT("Nov", "Nov"), LOCTEXT("Dec", "Dec")};

	const FBharatGameTime Time = GetGameTime();
	const int32 Hour12 = Time.Hour % 12 == 0 ? 12 : Time.Hour % 12;
	const FText AmPm = Time.Hour < 12 ? LOCTEXT("AM", "AM") : LOCTEXT("PM", "PM");
	return FText::Format(LOCTEXT("HudDateTime", "{0} {1} {2} · {3}:{4} {5}"),
		Weekdays[FMath::Clamp(Time.Weekday, 0, 6)], FText::AsNumber(Time.Day), Months[FMath::Clamp(Time.Month - 1, 0, 11)],
		FText::AsNumber(Hour12), FText::FromString(FString::Printf(TEXT("%02d"), Time.Minute)), AmPm);
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatTimeSetCommand(
	TEXT("Bharat.Time.Set"),
	TEXT("Bharat.Time.Set <unix seconds UTC | 0>: freezes the game clock at a real timestamp (0 returns to the live clock)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UBharatTimeSubsystem* Time = World ? World->GetSubsystem<UBharatTimeSubsystem>() : nullptr)
		{
			Time->SetDebugUnixSeconds(Args.Num() > 0 ? FCString::Atoi64(*Args[0]) : 0);
			const FBharatGameTime Now = Time->GetGameTime();
			UE_LOG(LogBharatCore, Display, TEXT("Game time %04d-%02d-%02d %02d:%02d (day %lld)"), Now.Year, Now.Month, Now.Day, Now.Hour, Now.Minute, Now.GameDayIndex);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
