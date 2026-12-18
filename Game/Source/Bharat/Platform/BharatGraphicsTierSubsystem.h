// Copyright [Working title]. All rights reserved.

#pragma once

#include "Containers/Ticker.h"
#include "Core/BharatTypes.h"
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "BharatGraphicsTierSubsystem.generated.h"

class IConsoleObject;
struct FBharatDeviceTierRow;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatGraphicsTierChanged, EBharatGraphicsTier, Tier);

UCLASS()
class BHARAT_API UBharatGraphicsSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() bool bBenchmarkDone = false;
	UPROPERTY() float BenchmarkP10Fps = 0.f;
	UPROPERTY() float BenchmarkMedianFps = 0.f;
	/** -1 = automatic, otherwise EBharatGraphicsTier. */
	UPROPERTY() int32 ManualTier = -1;
	UPROPERTY() bool bWants60Fps = false;
	UPROPERTY() bool bBatterySaver = false;
	/** Build that ran the benchmark; a new build of the renderer re-runs it. */
	UPROPERTY() FString BenchmarkBuild;
};

/**
 * Graphics tier (docs/02 "Graphics tiers", DECISIONS D-605). RAM sets the ceiling, a known chipset can lower it and a
 * 15-second benchmark on first launch lowers it further. The player can override it in Settings. The tier's device
 * profile (Config/DefaultDeviceProfiles.ini) carries the engine CVars; this subsystem registers the bharat.* CVars
 * those profiles set and exposes the caps other systems read. 30 fps on every tier; 60 only on Ultra when asked.
 */
UCLASS()
class BHARAT_API UBharatGraphicsTierSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	EBharatGraphicsTier GetTier() const { return Tier; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	EBharatGraphicsTier GetAutomaticTier() const { return AutomaticTier; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	int32 GetMaxNpcs() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	int32 GetMaxCars() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	float GetDrawDistanceMeters() const;

	/** Manual override from Settings; bAutomatic returns to the detected tier. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Graphics")
	void SetManualTier(bool bAutomatic, EBharatGraphicsTier NewTier);

	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	bool IsManualTier() const { return Save.ManualTier >= 0; }

	UFUNCTION(BlueprintCallable, Category = "Bharat|Graphics")
	void SetWants60Fps(bool bWants);

	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	bool Wants60Fps() const { return Save.bWants60Fps; }

	/** True when this tier's profile allows a 60 fps option at all (Ultra). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	bool Can60Fps() const;

	UFUNCTION(BlueprintCallable, Category = "Bharat|Graphics")
	void SetBatterySaver(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	bool IsBatterySaver() const { return Save.bBatterySaver; }

	/** Starts the 15-second benchmark (first launch, or from Settings). Call on a quiet screen. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Graphics")
	void RunBenchmark();

	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	bool IsBenchmarkRunning() const { return BenchmarkHandle.IsValid(); }

	UFUNCTION(BlueprintPure, Category = "Bharat|Graphics")
	bool NeedsBenchmark() const;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Graphics")
	FBharatGraphicsTierChanged OnTierChanged;

	/** Picks a tier from facts and table rows. Static and pure for tests. */
	static EBharatGraphicsTier ChooseTier(float RamGb, const FString& Chipset, bool bVulkan, bool bBenchmarkRan, float BenchmarkP10Fps, const TArray<const FBharatDeviceTierRow*>& Rows);

	static constexpr float BenchmarkSeconds = 15.f;

private:
	void Decide();
	void ApplyTier(EBharatGraphicsTier NewTier);
	void ApplyFrameRate();
	bool TickBenchmark(float DeltaSeconds);
	void FinishBenchmark();
	void Persist() const;
	FString DeviceProfileName(EBharatGraphicsTier ForTier) const;

	struct FSaved
	{
		bool bBenchmarkDone = false;
		float BenchmarkP10Fps = 0.f;
		float BenchmarkMedianFps = 0.f;
		int32 ManualTier = -1;
		bool bWants60Fps = false;
		bool bBatterySaver = false;
		FString BenchmarkBuild;
	} Save;

	EBharatGraphicsTier Tier = EBharatGraphicsTier::Standard;
	EBharatGraphicsTier AutomaticTier = EBharatGraphicsTier::Standard;
	float BaseScreenPercentage = 100.f;
	TArray<double> BenchmarkFrames;
	double BenchmarkElapsed = 0.0;
	FTSTicker::FDelegateHandle BenchmarkHandle;
	IConsoleObject* DebugCommand = nullptr;
};
