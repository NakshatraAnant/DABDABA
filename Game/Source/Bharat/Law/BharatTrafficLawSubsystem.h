// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Law/BharatTrafficLawTypes.h"
#include "Rules/TrafficRules.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatTrafficLawSubsystem.generated.h"

class ABharatCharacter;
class ABharatTrafficCamera;
class ABharatTrafficLawNoParkingZone;
class ABharatVehiclePawn;

/** An offence somebody saw, kept for two minutes so a police player can write the challan. */
struct FBharatSeenOffence
{
	FName OffenceId;
	double At = 0.0;
	TWeakObjectPtr<ABharatCharacter> Offender;
};

DECLARE_MULTICAST_DELEGATE_ThreeParams(FBharatChallanIssued, ABharatCharacter*, FName, int64 /*Amount*/);

/**
 * Traffic law on the city server (docs/01_Game_design.md, "Traffic law"; docs/dev/CONTRACTS.md, section 9). Watches
 * player-driven vehicles, and punishes only what a camera or the police could see. Nakama prices the challan, counts
 * repeats and suspends licences; this class never decides an amount.
 */
UCLASS()
class BHARAT_API UBharatTrafficLawSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/**
	 * Records a challan with the backend and tells the driver's phone. IssuedBy is the camera, officer pawn or null.
	 * The same offence is not fined twice within the cooldown of the traffic settings.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Law")
	void IssueChallan(ABharatCharacter* Offender, FName OffenceId, AActor* IssuedBy, FName EvidenceKind);

	/** Server: an officer (player or NPC) reads a driver's papers; both see them and missing ones are fined. */
	void CheckDocuments(APawn* Officer, ABharatVehiclePawn* Vehicle);

	/** Server: a police player fines a driver for something that was really seen. False when it was not. */
	bool FineSeenOffence(ABharatCharacter* Officer, ABharatVehiclePawn* Vehicle, FName OffenceId);

	/** Offences seen on this vehicle in the last two minutes. */
	TArray<FName> GetSeenOffences(const ABharatVehiclePawn* Vehicle) const;

	/** Server: the phone of this player is open in their hand (WS-G calls it through the vehicle component). */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Law")
	void ReportPhoneUse(ABharatCharacter* Character, bool bInUse);

	/** Legal limit here: the lane's own sign, otherwise the zone's. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Law")
	float GetSpeedLimitKmh(const FVector& Location) const;

	void RegisterCamera(ABharatTrafficCamera* Camera);
	void UnregisterCamera(ABharatTrafficCamera* Camera);
	void RegisterNoParkingZone(ABharatTrafficLawNoParkingZone* Zone);
	void UnregisterNoParkingZone(ABharatTrafficLawNoParkingZone* Zone);

	/** Event for jobs, police bonuses and tests. */
	FBharatChallanIssued OnChallanIssued;

private:
	struct FTrack
	{
		float SecondsOver = 0.f;
		float WrongWayM = 0.f;
		float ParkedSeconds = 0.f;
		bool bParkingFined = false;
		TWeakObjectPtr<ABharatCharacter> LastDriver;
		// Signal being approached
		bool bApproaching = false;
		FVector StopLine = FVector::ZeroVector;
		FVector StopDirection = FVector::ForwardVector;
		FIntPoint SignalTile = FIntPoint::ZeroValue;
		int32 SignalIndex = INDEX_NONE;
		int32 SignalGroup = 0;
		double SignedDistanceM = 0.0;
		TArray<FBharatSeenOffence> Seen;
	};

	void Watch(ABharatVehiclePawn& Vehicle, FTrack& Track, float Seconds);
	void WatchParked(ABharatVehiclePawn& Vehicle, FTrack& Track, float Seconds);
	bool UpdateSignal(const ABharatVehiclePawn& Vehicle, FTrack& Track);
	bool IsNoParking(const FVector& Location) const;
	void HandleOffence(ABharatVehiclePawn& Vehicle, FTrack& Track, ABharatCharacter* Offender, FName OffenceId);
	ABharatTrafficCamera* FindCamera(const ABharatVehiclePawn& Vehicle) const;
	APawn* FindPoliceWitness(const ABharatVehiclePawn& Vehicle, bool& bOutNpc) const;
	static FString CooldownKey(const FString& CharacterId, FName OffenceId) { return CharacterId + TEXT("/") + OffenceId.ToString(); }

	TMap<TWeakObjectPtr<ABharatVehiclePawn>, FTrack> Tracks;
	TArray<TWeakObjectPtr<ABharatTrafficCamera>> Cameras;
	TArray<TWeakObjectPtr<ABharatTrafficLawNoParkingZone>> NoParkingZones;
	/** Character and offence to the world time when it may be fined again. */
	TMap<FString, double> FinedUntil;
	TSet<TWeakObjectPtr<ABharatCharacter>> PhoneUsers;
	float Accumulated = 0.f;
};
