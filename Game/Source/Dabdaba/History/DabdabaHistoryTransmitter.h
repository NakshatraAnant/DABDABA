// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/HistoryMechanics.h"

#include "DabdabaHistoryTransmitter.generated.h"

class UStaticMeshComponent;

/**
 * The secret transmitter of the Quit India mission (docs/history/quit_india_secret_radio.md). The server owns its
 * state and runs the engine-free radio rules (HistoryMechanics.h); clients only see the replicated dial, signal and
 * on-air light, and send their dial input through UDabdabaHistoryPlayerComponent.
 */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaHistoryTransmitter : public AActor
{
	GENERATED_BODY()

public:
	ADabdabaHistoryTransmitter();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: configures the radio from the mission's mechanics. */
	void Configure(const dabdaba::rules::history::FRadioConfig& InConfig, int32 Seed);

	/** Server: installs one carried part. False if the part is already in or the set is complete. */
	bool InstallPart(FName PartId);

	/** Server: switches on air (needs a complete set and the set unpacked). */
	bool SetOnAir(bool bOn);

	/** Server: advances one broadcast step with the operator's dial input (m/s, clamped by the rules). Returns segments finished. */
	int32 StepBroadcast(float DialInputMPerSecond, float DeltaSeconds);

	/** Server: packs the set into its trunk (goes off air) or unpacks it at a new station. */
	void Pack();
	void Unpack(const FTransform& Where);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool IsAssembled() const { return InstalledParts >= Config.PartsRequired; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool IsOnAir() const { return bOnAir; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	bool IsPacked() const { return bPacked; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	float GetDial() const { return Dial; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	float GetSignalQuality() const { return SignalQuality; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|History")
	int32 GetInstalledParts() const { return InstalledParts; }

	/** Seconds continuously on air: what the detection vans need to sharpen their bearings. */
	double GetContinuousOnAirSeconds() const { return State.ContinuousOnAirSeconds; }

	/** Checkpoint save and restore. */
	struct FSaved
	{
		dabdaba::rules::history::FRadioState State;
		FTransform Transform;
		bool bPacked = false;
	};
	FSaved Save() const;
	void Restore(const FSaved& Saved);

	/** The first transmitter in the world. */
	static ADabdabaHistoryTransmitter* Find(const UWorld* World);

protected:
	void SyncReplicated();

	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|History")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(Replicated)
	float Dial = 0.f;

	UPROPERTY(Replicated)
	float SignalQuality = 0.f;

	UPROPERTY(Replicated)
	bool bOnAir = false;

	UPROPERTY(Replicated)
	bool bPacked = false;

	UPROPERTY(Replicated)
	int32 InstalledParts = 0;

	dabdaba::rules::history::FRadioConfig Config;
	dabdaba::rules::history::FRadioState State;
	FRandomStream Drift;
};
