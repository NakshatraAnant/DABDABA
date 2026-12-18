// Copyright [Working title]. All rights reserved.

#include "LiveOps/BharatLiveOpsSubsystem.h"

#include "Core/BharatContentSubsystem.h"
#include "Core/BharatTimeSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Rules/StoreRules.h"

namespace
{
	constexpr int64 SecondsPerDay = 86400;

	FString OccurrenceKey(const FBharatEventOccurrence& Occurrence)
	{
		return FString::Printf(TEXT("%s@%lld"), *Occurrence.EventId.ToString(), Occurrence.StartUnix);
	}
}

int64 UBharatLiveOpsSubsystem::IstDayIndex(int64 UnixSeconds)
{
	const int64 Shifted = UnixSeconds + IstOffsetSeconds;
	return Shifted >= 0 ? Shifted / SecondsPerDay : (Shifted - SecondsPerDay + 1) / SecondsPerDay;
}

int32 UBharatLiveOpsSubsystem::IstWeekday(int64 UnixSeconds)
{
	// Day 0 (1970-01-01) was a Thursday, which is weekday 3 counting from Monday = 0.
	return static_cast<int32>(((IstDayIndex(UnixSeconds) + 3) % 7 + 7) % 7);
}

int64 UBharatLiveOpsSubsystem::IstMidnightUnix(int64 DayIndex)
{
	return DayIndex * SecondsPerDay - IstOffsetSeconds;
}

bool UBharatLiveOpsSubsystem::ParseIstDate(const FString& Date, int64& OutDayIndex)
{
	TArray<FString> Parts;
	if (Date.ParseIntoArray(Parts, TEXT("-")) != 3)
	{
		return false;
	}
	const int32 Year = FCString::Atoi(*Parts[0]);
	const int32 Month = FCString::Atoi(*Parts[1]);
	const int32 Day = FCString::Atoi(*Parts[2]);
	if (!FDateTime::Validate(Year, Month, Day, 0, 0, 0, 0))
	{
		return false;
	}
	OutDayIndex = FDateTime(Year, Month, Day).ToUnixTimestamp() / SecondsPerDay;
	return true;
}

TArray<FBharatEventOccurrence> UBharatLiveOpsSubsystem::ExpandRow(const FBharatLiveEventRow& Row, int64 FromUnix, int64 ToUnix)
{
	TArray<FBharatEventOccurrence> Out;
	auto Make = [&Row](int64 Start, int64 End)
	{
		FBharatEventOccurrence Occurrence;
		Occurrence.EventId = FName(*Row.Id);
		Occurrence.Kind = Row.Kind;
		Occurrence.DisplayName = Row.DisplayName;
		Occurrence.StartUnix = Start;
		Occurrence.EndUnix = End;
		if (Row.Variants.Num() > 0)
		{
			// Day number decides the variant, so the evening event rotates and every machine agrees.
			const uint32 Hash = GetTypeHash(Start / 60) ^ GetTypeHash(Row.Id);
			Occurrence.Variant = Row.Variants[Hash % static_cast<uint32>(Row.Variants.Num())];
		}
		return Occurrence;
	};

	if (Row.Kind == TEXT("season"))
	{
		int64 StartDay = 0;
		int64 EndDay = 0;
		if (ParseIstDate(Row.StartDate, StartDay) && ParseIstDate(Row.EndDate, EndDay) && EndDay >= StartDay)
		{
			const int64 Start = IstMidnightUnix(StartDay);
			const int64 End = IstMidnightUnix(EndDay + 1);
			if (End > FromUnix && Start < ToUnix)
			{
				Out.Add(Make(Start, End));
			}
		}
		return Out;
	}

	const int64 Duration = FMath::Max<int64>(Row.DurationMinutes, 1) * 60;
	const int64 FirstDay = IstDayIndex(FromUnix - Duration);
	const int64 LastDay = IstDayIndex(ToUnix);
	for (int64 Day = FirstDay; Day <= LastDay; ++Day)
	{
		const int64 Start = IstMidnightUnix(Day) + Row.StartHourIst * 3600 + Row.StartMinute * 60;
		if (Row.Weekday >= 0 && IstWeekday(Start) != Row.Weekday)
		{
			continue;
		}
		if (Start + Duration > FromUnix && Start < ToUnix)
		{
			Out.Add(Make(Start, Start + Duration));
		}
	}
	return Out;
}

void UBharatLiveOpsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UBharatContentSubsystem>();
	Super::Initialize(Collection);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBharatLiveOpsSubsystem::Tick), 5.f);
#if BHARAT_WITH_DEBUG_COMMANDS
	DebugCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("Bharat.LiveOps.Schedule"),
		TEXT("Bharat.LiveOps.Schedule [hours] - lists events in the next N hours (default 48)"),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			const int64 Now = GetNowUnix();
			const int64 Hours = Args.Num() > 0 ? FMath::Max(1, FCString::Atoi(*Args[0])) : 48;
			for (const FBharatEventOccurrence& Occurrence : GetUpcoming(Now, Hours * 3600))
			{
				UE_LOG(LogBharatLiveOps, Display, TEXT("%s %s start %s IST (%+lld min) variant '%s'"), *Occurrence.EventId.ToString(), *Occurrence.Kind,
					*FDateTime::FromUnixTimestamp(Occurrence.StartUnix + IstOffsetSeconds).ToString(TEXT("%a %d %b %H:%M")),
					(Occurrence.StartUnix - Now) / 60, *Occurrence.Variant);
			}
			FBharatEventOccurrence Season;
			UE_LOG(LogBharatLiveOps, Display, TEXT("Season: %s; store week %lld"), GetCurrentSeason(Now, Season) ? *Season.EventId.ToString() : TEXT("none"), GetStoreRotationWeek(Now));
		}), ECVF_Default);
#endif
}

void UBharatLiveOpsSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	if (DebugCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(DebugCommand);
		DebugCommand = nullptr;
	}
	Super::Deinitialize();
}

TArray<const FBharatLiveEventRow*> UBharatLiveOpsSubsystem::Rows() const
{
	const UBharatContentSubsystem* Content = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBharatContentSubsystem>() : nullptr;
	return Content ? Content->GetAllRows<FBharatLiveEventRow>(TEXT("Events")) : TArray<const FBharatLiveEventRow*>();
}

int64 UBharatLiveOpsSubsystem::GetNowUnix() const
{
	if (ClockOverride > 0)
	{
		return ClockOverride;
	}
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	const UBharatTimeSubsystem* Time = World ? World->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
	return Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
}

TArray<FBharatEventOccurrence> UBharatLiveOpsSubsystem::GetUpcoming(int64 NowUnix, int64 HorizonSeconds) const
{
	TArray<FBharatEventOccurrence> Out;
	for (const FBharatLiveEventRow* Row : Rows())
	{
		if (Row && Row->Kind != TEXT("season"))
		{
			Out.Append(ExpandRow(*Row, NowUnix, NowUnix + HorizonSeconds));
		}
	}
	Out.Sort([](const FBharatEventOccurrence& A, const FBharatEventOccurrence& B) { return A.StartUnix < B.StartUnix; });
	return Out;
}

TArray<FBharatEventOccurrence> UBharatLiveOpsSubsystem::GetActive(int64 NowUnix) const
{
	return GetUpcoming(NowUnix, 1).FilterByPredicate([NowUnix](const FBharatEventOccurrence& Occurrence) { return Occurrence.IsActive(NowUnix); });
}

bool UBharatLiveOpsSubsystem::GetCurrentSeason(int64 NowUnix, FBharatEventOccurrence& OutSeason) const
{
	for (const FBharatLiveEventRow* Row : Rows())
	{
		if (Row && Row->Kind == TEXT("season"))
		{
			for (const FBharatEventOccurrence& Occurrence : ExpandRow(*Row, NowUnix, NowUnix + 1))
			{
				OutSeason = Occurrence;
				return true;
			}
		}
	}
	return false;
}

int64 UBharatLiveOpsSubsystem::GetStoreRotationWeek(int64 NowUnix) const
{
	int32 Weekday = 0;
	int32 Hour = 10;
	for (const FBharatLiveEventRow* Row : Rows())
	{
		if (Row && Row->Kind == TEXT("store_rotation"))
		{
			Weekday = FMath::Max(Row->Weekday, 0);
			Hour = Row->StartHourIst;
		}
	}
	return bharat::rules::StoreRotationWeek(NowUnix, Weekday, Hour);
}

bool UBharatLiveOpsSubsystem::Tick(float)
{
	const int64 Now = GetNowUnix();
	if (LastTickUnix == 0)
	{
		// First tick: events already running count as started, so a mid-event join does not re-announce them.
		for (const FBharatEventOccurrence& Occurrence : GetActive(Now))
		{
			StartedSent.Add(OccurrenceKey(Occurrence));
			SoonSent.Add(OccurrenceKey(Occurrence));
		}
	}
	LastTickUnix = Now;

	TMap<FName, int32> NotifyBefore;
	for (const FBharatLiveEventRow* Row : Rows())
	{
		if (Row)
		{
			NotifyBefore.Add(FName(*Row->Id), Row->NotifyMinutesBefore);
		}
	}
	for (const FBharatEventOccurrence& Occurrence : GetUpcoming(Now - 3600, 2 * 3600 + 3600))
	{
		const FString Key = OccurrenceKey(Occurrence);
		const int32 Before = NotifyBefore.FindRef(Occurrence.EventId);
		if (Before > 0 && Now >= Occurrence.StartUnix - Before * 60 && Now < Occurrence.StartUnix && !SoonSent.Contains(Key))
		{
			SoonSent.Add(Key);
			OnEventSoon.Broadcast(Occurrence);
		}
		if (Occurrence.IsActive(Now) && !StartedSent.Contains(Key))
		{
			StartedSent.Add(Key);
			UE_LOG(LogBharatLiveOps, Log, TEXT("Event started: %s (%s)"), *Occurrence.EventId.ToString(), *Occurrence.Variant);
			OnEventStarted.Broadcast(Occurrence);
		}
		if (Now >= Occurrence.EndUnix && StartedSent.Contains(Key) && !EndedSent.Contains(Key))
		{
			EndedSent.Add(Key);
			OnEventEnded.Broadcast(Occurrence);
		}
	}
	// Keys older than two days can never match again.
	if (SoonSent.Num() + StartedSent.Num() + EndedSent.Num() > 300)
	{
		auto Prune = [Now](TSet<FString>& Set)
		{
			for (auto It = Set.CreateIterator(); It; ++It)
			{
				FString Id;
				FString StartText;
				if (It->Split(TEXT("@"), &Id, &StartText) && FCString::Atoi64(*StartText) < Now - 2 * SecondsPerDay)
				{
					It.RemoveCurrent();
				}
			}
		};
		Prune(SoonSent);
		Prune(StartedSent);
		Prune(EndedSent);
	}
	return true;
}
