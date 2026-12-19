// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "DabdabaTimeSubsystem.generated.h"

UENUM(BlueprintType)
enum class EDabdabaSeason : uint8
{
	DryWinter,
	Summer,
	Monsoon,
	PostMonsoon
};

/** Game time snapshot for UI and gameplay (1 game day = 4 real hours, real IST calendar; DECISIONS.md D-020). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaGameTime
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Time") int32 Year = 1970;
	UPROPERTY(BlueprintReadOnly, Category = "Time") int32 Month = 1;
	UPROPERTY(BlueprintReadOnly, Category = "Time") int32 Day = 1;
	/** 0 = Monday ... 6 = Sunday. */
	UPROPERTY(BlueprintReadOnly, Category = "Time") int32 Weekday = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Time") int32 Hour = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Time") int32 Minute = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Time") float DayFraction = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Time") int64 GameDayIndex = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Time") EDabdabaSeason Season = EDabdabaSeason::DryWinter;
};

/**
 * The one game clock. Clients add the offset to the server's clock that the game state replicates, so every phone
 * agrees on the time of day, ambient traffic seeds and event schedules.
 */
UCLASS()
class DABDABA_API UDabdabaTimeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Real UTC Unix seconds, corrected to the server's clock. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Time")
	int64 GetServerUnixSeconds() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Time")
	FDabdabaGameTime GetGameTime() const;

	/** True between game 19:00 and 06:00. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Time")
	bool IsNight() const;

	/** HUD text, for example "Sat 14 Jun · 7:42 PM" (Main HUD mockup). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Time")
	FText GetHudDateTimeText() const;

	/** Called by the game state when the server's clock replicates. */
	void SetServerClockOffsetSeconds(double InOffsetSeconds) { ServerClockOffsetSeconds = InOffsetSeconds; }
	double GetServerClockOffsetSeconds() const { return ServerClockOffsetSeconds; }

	/** Forces a fixed time for tests and the debug command. Pass 0 to return to the real clock. */
	void SetDebugUnixSeconds(int64 InUnixSeconds) { DebugUnixSeconds = InUnixSeconds; }

	static FDabdabaGameTime ToGameTime(int64 UnixSecondsUtc);

private:
	double ServerClockOffsetSeconds = 0.0;
	int64 DebugUnixSeconds = 0;
};
