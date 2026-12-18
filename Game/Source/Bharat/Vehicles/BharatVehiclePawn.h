// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Economy/BharatInteractable.h"
#include "Vehicles/BharatVehicleSetup.h"
#include "Vehicles/BharatVehicleTypes.h"
#include "WheeledVehiclePawn.h"
#include "World/BharatTrafficTypes.h"

#include "BharatVehiclePawn.generated.h"

class ABharatCharacter;
class FJsonObject;
class UBharatTwoWheelerComponent;
class UBharatVehicleDamageComponent;
class UBharatVehicleDocumentsComponent;
class UBharatVehicleFuelComponent;
class UCameraComponent;
class UChaosWheeledVehicleMovementComponent;
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatVehicleCrashEvent, const FBharatCrashInfo&, Crash);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatDriverChangedEvent, ABharatCharacter*, NewDriver, ABharatCharacter*, OldDriver);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatHornEvent, ABharatVehiclePawn*, Vehicle);

/**
 * Every drivable vehicle (docs/dev/CONTRACTS.md, section 9). One class for all rows of the Vehicles table: the row id
 * decides mass, engine, gearbox, wheels, tank, seats and rules; a Blueprint child per model adds only mesh and sounds.
 * The server simulates it, decides crashes, injuries, fuel and breakdowns, and owns who sits where.
 */
UCLASS()
class BHARAT_API ABharatVehiclePawn : public AWheeledVehiclePawn, public IBharatInteractable
{
	GENERATED_BODY()

public:
	explicit ABharatVehiclePawn(const FObjectInitializer& ObjectInitializer);

	/**
	 * Server: spawns a vehicle of a row, with the Blueprint of DA_TrafficVisuals when there is one. OwnedId is the
	 * backend id of a player's own vehicle, empty for city vehicles. Null for an unknown row.
	 */
	static ABharatVehiclePawn* SpawnVehicle(UWorld* World, FName RowId, const FString& OwnedId, const FTransform& Transform, const FString& OwnerId = FString());

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// --- Contract surface ---

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	FName GetVehicleRowId() const { return VehicleRowId; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	const FString& GetOwnedVehicleId() const { return OwnedVehicleId; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	EBharatVehicleClass GetVehicleClass() const { return Setup.Class; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	ABharatCharacter* GetDriver() const { return SeatOccupants.Num() > 0 ? SeatOccupants[0].Get() : nullptr; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	TArray<ABharatCharacter*> GetPassengers() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	float GetSpeedKmh() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	int32 GetGear() const;

	/** Litres, or kilograms for CNG vehicles. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	float GetFuelLitres() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	bool IsBrokenDown() const;

	/** Server: every crash hard enough to matter. */
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Vehicle")
	FBharatVehicleCrashEvent OnCrash;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Vehicle")
	FBharatDriverChangedEvent OnDriverChanged;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Vehicle")
	FBharatHornEvent OnHorn;

	// --- Seats (server) ---

	/** Seats people are meant to use. Two-wheelers and autos physically take one more, which is an offence. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	int32 GetRatedSeats() const { return RatedSeats; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	int32 GetOccupantCount() const;

	/** Seat of a character, INDEX_NONE when not aboard. 0 is the driver. */
	int32 GetSeatOf(const ABharatCharacter* Character) const;

	/** First seat this character may take: the driver's when free, then passengers'. INDEX_NONE when full. */
	int32 FindFreeSeat(bool bPreferDriver) const;

	/** Server: puts a character in a seat after every check (reach, lock, injuries, faction, speed). */
	bool EnterVehicle(ABharatCharacter* Character, int32 Seat, FText& OutReason);

	/** Server: lets a character out beside the vehicle. Refused above walking pace unless forced. */
	bool ExitVehicle(ABharatCharacter* Character, bool bForced);

	/** Server: a fall or a tip-over: everybody comes off and is hurt by the speed. */
	void ThrowRiders(float SpeedKmh);

	/** Whether this character may take the wheel without stealing it. */
	bool IsAuthorisedDriver(const ABharatCharacter* Character) const;

	/** Server: the owner locks or unlocks it. */
	bool SetLocked(const ABharatCharacter* By, bool bNewLocked);

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	bool IsLocked() const { return bLocked; }

	/** Backend character id of the owner; empty for city vehicles. Server only. */
	const FString& GetOwnerCharacterId() const { return OwnerCharacterId; }

	// --- Controls (driver's phone; touch buttons and Enhanced Input both end here) ---

	UFUNCTION(BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void SetThrottleInput(float Value) { RequestedThrottle = FMath::Clamp(Value, 0.f, 1.f); }

	UFUNCTION(BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void SetBrakeInput(float Value) { RequestedBrake = FMath::Clamp(Value, 0.f, 1.f); }

	UFUNCTION(BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void SetSteeringInput(float Value) { RequestedSteer = FMath::Clamp(Value, -1.f, 1.f); }

	UFUNCTION(BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void SetHandbrake(bool bOn);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void PressHorn();

	UFUNCTION(BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void ShiftUp();

	UFUNCTION(BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void ShiftDown();

	/** Asks the server to let the local player out (the context button while seated). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void RequestExit();

	/** Automatic gears (the default) or manual. Scooters and automatics stay automatic. */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void ServerSetAutomaticGears(bool bAutomatic);

	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void ServerSetIndicator(EBharatIndicator NewIndicator);

	/** Learner's L plate (D-022). */
	UFUNCTION(Server, Reliable, BlueprintCallable, Category = "Bharat|Vehicle|Input")
	void ServerSetLPlate(bool bFitted);

	/** Full help by default. Changes only what the phone does with the rider's thumbs, never the physics. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bharat|Vehicle|Input")
	EBharatDrivingAssist AssistLevel = EBharatDrivingAssist::Full;

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	EBharatIndicator GetIndicator() const { return Indicator; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	bool HasLPlate() const { return bLPlate; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Vehicle")
	bool IsTippedOver() const { return bTippedOver; }

	// --- State others read ---

	const FBharatVehicleRow* GetRow() const;
	const FBharatVehicleSetup& GetSetup() const { return Setup; }

	/** Friction coefficient under the tyres now: surface, rain, puddles and wear. */
	double GetTyreGrip() const { return TyreGrip; }

	UBharatVehicleFuelComponent* GetFuel() const { return Fuel; }
	UBharatVehicleDamageComponent* GetDamage() const { return Damage; }
	UBharatVehicleDocumentsComponent* GetDocuments() const { return Documents; }
	UBharatTwoWheelerComponent* GetTwoWheeler() const { return TwoWheeler; }

	/** Mechanics' repair hook (Jobs/BharatMechanicJob.cpp calls it by name with one FName). Server only. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Vehicle")
	void ApplyRepair(FName RepairKind);

	/** Server: people turn an auto back onto its wheels or pick up a bike. */
	bool SetUpright(const ABharatCharacter* By);

	/** Server: the one copy of an owned vehicle in this city, or null while it is in the garage. */
	static ABharatVehiclePawn* FindOwned(const UWorld* World, const FString& OwnedId);

	/** Server: sends fuel and damage of an owned vehicle to Nakama. Does nothing for city vehicles. */
	void SaveCondition();

	/** Server: puts back what SaveCondition sent. An empty object (a vehicle never driven) changes nothing. */
	void RestoreCondition(const FJsonObject& Saved);

	/** Server: marks this as the networked twin of an ambient car. */
	void SetPromotedFrom(const FBharatTrafficAgentRef& Ref);
	bool IsPromotedNpc() const { return PromotedFrom.IsValid(); }

	/** Server: a crash from a known change of speed. Public for tests and the debug command. */
	void HandleCrash(const FBharatCrashInfo& Crash);

	// --- IBharatInteractable ---
	virtual FText GetInteractionLabel(APawn* User) const override;
	virtual bool CanInteract(APawn* User) const override;
	virtual void Interact(APawn* User) override;

	/** People can open a door from this far (cm, from the vehicle's surface). */
	static constexpr float ReachCm = 250.f;

protected:
	UFUNCTION()
	void OnRep_VehicleRowId();

	UFUNCTION()
	void OnRep_Seats();

	UFUNCTION()
	void OnRep_PromotedFrom();

	UFUNCTION()
	void OnRep_AutomaticGears();

	UFUNCTION(Server, Reliable)
	void ServerHorn();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastHorn();

	UFUNCTION()
	void HandleMeshHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UFUNCTION()
	void HandleOccupantVehicleChanged(ABharatCharacter* Character, AActor* NewVehicle);

	/** The vehicle model, a row id of the Vehicles table. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, ReplicatedUsing = OnRep_VehicleRowId, Category = "Bharat|Vehicle")
	FName VehicleRowId = TEXT("bike_commuter_100");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> InputMapping;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> ThrottleAction;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> BrakeAction;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> SteerAction;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> HandbrakeAction;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> HornAction;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> ShiftUpAction;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> ShiftDownAction;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> ExitAction;

private:
	void ConfigureFromRow();
	void UpdateDriverInput(float DeltaSeconds);
	void UpdateRoad(float DeltaSeconds);
	void UpdatePower();
	void UpdateServer(float DeltaSeconds);
	void UpdateTipOver(float DeltaSeconds);
	void ReleaseSeat(int32 Seat);
	void AttachOccupant(ABharatCharacter* Character, int32 Seat);
	FVector FindExitLocation(const ABharatCharacter* Character, int32 Seat) const;
	UChaosWheeledVehicleMovementComponent* GetWheeledMovement() const;
	APlayerController* GetDriverController() const;
	void HurtOccupants(const FBharatCrashInfo& Crash);
	void HitPerson(ABharatCharacter* Victim, const FVector& Location, float SpeedKmh);
	EBharatVehiclePanel PanelAt(const FVector& WorldLocation) const;
	int32 GetPhysicalSeats() const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBharatVehicleFuelComponent> Fuel;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBharatVehicleDamageComponent> Damage;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBharatVehicleDocumentsComponent> Documents;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBharatTwoWheelerComponent> TwoWheeler;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> ChaseCamera;

	/** Index 0 is the driver. Empty seats are null. */
	UPROPERTY(ReplicatedUsing = OnRep_Seats)
	TArray<TObjectPtr<ABharatCharacter>> SeatOccupants;

	UPROPERTY(Replicated)
	FString OwnedVehicleId;
	UPROPERTY(Replicated)
	bool bLocked = false;
	UPROPERTY(Replicated)
	bool bLPlate = false;
	UPROPERTY(Replicated)
	bool bTippedOver = false;
	UPROPERTY(Replicated)
	EBharatIndicator Indicator = EBharatIndicator::Off;
	UPROPERTY(ReplicatedUsing = OnRep_AutomaticGears)
	bool bAutomaticGears = true;
	UPROPERTY(ReplicatedUsing = OnRep_PromotedFrom)
	FBharatTrafficAgentRef PromotedFrom;

	FString OwnerCharacterId;

	/** Server: puts an empty vehicle back in the garage when its owner has left the city. */
	void CheckAbandoned();

	FTimerHandle AbandonedTimer;
	int32 MinutesAbandoned = 0;
	FBharatVehicleSetup Setup;
	FName ConfiguredRowId;
	int32 RatedSeats = 2;
	double TyreGrip = 0.85;
	float SurfacePunctureRisk = 1.f;
	float AppliedGrip = -1.f;
	float AppliedPower = -1.f;

	float RequestedThrottle = 0.f;
	float RequestedBrake = 0.f;
	float RequestedSteer = 0.f;

	float RoadCheckSeconds = 0.f;
	float ServerStepSeconds = 0.f;
	float StepDistanceKm = 0.f;
	float SecondsAboveTip = 0.f;
	double LastCrashSeconds = -10.0;
	double LastHornSeconds = -10.0;
	/** Velocity at the start of this frame, before the physics step that may report a hit. */
	FVector VelocityBeforeHit = FVector::ZeroVector;
	bool bChangingSeats = false;
	TWeakObjectPtr<ABharatCharacter> LastKnownDriver;
	/** People hit in this contact, so one collision hurts once. */
	TMap<TWeakObjectPtr<AActor>, double> RecentlyHit;
};
