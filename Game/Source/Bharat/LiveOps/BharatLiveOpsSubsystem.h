// Copyright [Working title]. All rights reserved.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "LiveOps/BharatLiveOpsTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "BharatLiveOpsSubsystem.generated.h"

class IConsoleObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatLiveEventSignal, const FBharatEventOccurrence&, Occurrence);

/**
 * Live ops calendar (docs/01 "Live ops"): the 9 pm IST evening event, the weekly rhythm, the Monday store rotation
 * and seasons, all from data/tables/events.json. Times are computed from the server clock, so every client and
 * server agrees without a scheduler service. Gameplay systems bind OnEventStarted / OnEventEnded on the server;
 * clients use OnEventSoon to show a phone notification.
 */
UCLASS()
class BHARAT_API UBharatLiveOpsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Occurrences that start in [NowUnix - their duration, NowUnix + HorizonSeconds), sorted by start. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|LiveOps")
	TArray<FBharatEventOccurrence> GetUpcoming(int64 NowUnix, int64 HorizonSeconds) const;

	UFUNCTION(BlueprintCallable, Category = "Bharat|LiveOps")
	TArray<FBharatEventOccurrence> GetActive(int64 NowUnix) const;

	/** The season running at NowUnix; false between seasons. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|LiveOps")
	bool GetCurrentSeason(int64 NowUnix, FBharatEventOccurrence& OutSeason) const;

	/** Store rotation week number (changes every Monday 10:00 IST); the store's featured items derive from it. */
	UFUNCTION(BlueprintPure, Category = "Bharat|LiveOps")
	int64 GetStoreRotationWeek(int64 NowUnix) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|LiveOps")
	int64 GetNowUnix() const;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|LiveOps")
	FBharatLiveEventSignal OnEventSoon;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|LiveOps")
	FBharatLiveEventSignal OnEventStarted;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|LiveOps")
	FBharatLiveEventSignal OnEventEnded;

	/** Pure schedule maths, public for tests. Weekday 0 = Monday; -1 = every day. */
	static TArray<FBharatEventOccurrence> ExpandRow(const FBharatLiveEventRow& Row, int64 FromUnix, int64 ToUnix);
	static int64 IstDayIndex(int64 UnixSeconds);
	static int32 IstWeekday(int64 UnixSeconds);
	static int64 IstMidnightUnix(int64 DayIndex);
	static bool ParseIstDate(const FString& Date, int64& OutDayIndex);

	static constexpr int64 IstOffsetSeconds = 19800;

	/** Test hook: a fixed clock instead of the server clock. 0 clears it. */
	void SetClockOverride(int64 UnixSeconds) { ClockOverride = UnixSeconds; }

private:
	bool Tick(float DeltaSeconds);
	TArray<const FBharatLiveEventRow*> Rows() const;

	FTSTicker::FDelegateHandle TickHandle;
	TSet<FString> SoonSent;
	TSet<FString> StartedSent;
	TSet<FString> EndedSent;
	int64 LastTickUnix = 0;
	int64 ClockOverride = 0;
	IConsoleObject* DebugCommand = nullptr;
};
