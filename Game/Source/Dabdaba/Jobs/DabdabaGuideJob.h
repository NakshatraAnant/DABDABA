// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/DabdabaJobBase.h"

#include "DabdabaGuideJob.generated.h"

class ADabdabaHeritageSite;

/**
 * Heritage tour guide (docs/05): a player who finished a site's mission and quiz leads visitors round that site. The
 * server counts the stops, the time spent at each, and who really stood there. A small party of city visitors always
 * joins; other players come along by walking with the guide. Nakama checks the licence again and sets the pay.
 */
UCLASS()
class DABDABA_API UDabdabaGuideJob : public UDabdabaJobBase
{
	GENERATED_BODY()

public:
	virtual void TickJob(float DeltaSeconds) override;
	virtual void HandleAction(const FDabdabaJobActionRequest& Request) override;

	/** Visitors who heard enough of the tour, longest first, at most MaxCount. Seconds is what each one heard. */
	static TArray<FString> PickAttendees(const TMap<FString, float>& Seconds, float TotalSeconds, float MinShare, int32 MaxCount);

	/** The dataset summary cut into one part for each stop, in order. A short text repeats its last part. */
	static FString PartForStop(const FString& Summary, int32 Stop, int32 StopCount);

private:
	void Reset();
	void StartTour();
	void ShowStop();
	void FinishTour();
	/** The licensed site the worker stands in, or null with the reason. */
	ADabdabaHeritageSite* FindSite(FText& OutReason) const;

	TWeakObjectPtr<ADabdabaHeritageSite> Site;
	TArray<FVector> Stops;
	FString Summary;
	TMap<FString, float> HeardSeconds;
	int32 StopIndex = 0;
	int32 CityVisitors = 0;
	float StopSeconds = 0.f;
	float TalkSeconds = 0.f;
	double TourStartS = 0.0;
};
