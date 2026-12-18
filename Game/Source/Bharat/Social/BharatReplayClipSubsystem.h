// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatReplayClipSubsystem.generated.h"

/** One player at one moment of the rolling recording. */
struct BHARAT_API FBharatClipSample
{
	FVector Location = FVector::ZeroVector;
	float Yaw = 0.f;
	float SpeedKmh = 0.f;
	bool bInVehicle = false;
	bool bDowned = false;
	uint8 FirLevel = 0;
};

/** All players at one moment. */
struct BHARAT_API FBharatClipFrame
{
	double TimeSeconds = 0.0;
	TMap<FString, FBharatClipSample> Players;
};

/** Rolling window of frames. Plain data so tests can drive the clock. */
struct BHARAT_API FBharatClipBuffer
{
	static constexpr double WindowSeconds = 60.0;

	void Add(FBharatClipFrame&& Frame);

	/** Frames from the last 60 seconds that hold the two players and anyone within RadiusCm of either of them. */
	TArray<FBharatClipFrame> Extract(double NowSeconds, const FString& ReporterId, const FString& TargetId, double RadiusCm) const;

	int32 Num() const { return Frames.Num(); }

private:
	TArray<FBharatClipFrame> Frames;
};

/**
 * Dedicated server: a rolling 60-second recording of player movement and state, kept in memory, so a report carries
 * proof (docs/01 "Safety"). Nothing is written unless a player files a report. Clips go to BHARAT_CLIP_STORAGE_DIR
 * and are deleted after 30 days. They hold movement and state only, never voice (legal/DATA_INVENTORY.md row 10).
 */
UCLASS()
class BHARAT_API UBharatReplayClipSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Freezes the window for a report. Returns a clip id, or empty when nothing is recorded. */
	FString CaptureClip(const FString& ReporterId, const FString& TargetId);

	/** Writes a captured clip and calls srv_report_clip. */
	void WriteAndAttach(const FString& ClipId, const FString& ReportId, const TArray<FString>& ChatLog);

	/** Deletes clips older than 30 days. Runs at start and every hour. Returns the number deleted. */
	static int32 DeleteExpiredClips(const FString& Directory, const FDateTime& NowUtc);

	static constexpr int32 RetentionDays = 30;
	static constexpr float SampleInterval = 0.2f;
	/** Bystanders within 100 m are kept so moderators see context. */
	static constexpr double ContextRadiusCm = 10000.0;
	static constexpr double UnattachedClipSeconds = 300.0;

	static FString ToJson(const TArray<FBharatClipFrame>& Frames, const FString& ReporterId, const FString& TargetId, const TArray<FString>& ChatLog);

private:
	struct FOpenClip
	{
		TArray<FBharatClipFrame> Frames;
		FString ReporterId;
		FString TargetId;
		double CapturedAt = 0.0;
	};

	void Sample();

	FBharatClipBuffer Buffer;
	TMap<FString, FOpenClip> OpenClips;
	FString StorageDir;
	float SampleAccumulator = 0.f;
	double NextCleanupAt = 0.0;
};
