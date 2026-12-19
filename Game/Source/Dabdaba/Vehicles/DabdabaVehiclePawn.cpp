// Copyright DABDABA. All rights reserved.

#include "Vehicles/DabdabaVehiclePawn.h"

#include "AbilitySystemComponent.h"
#include "Camera/CameraComponent.h"
#include "Character/DabdabaAbilitySystemComponent.h"
#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaCharacterTags.h"
#include "Character/DabdabaInjuryComponent.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/DabdabaCollision.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Law/DabdabaEvidenceSubsystem.h"
#include "Law/DabdabaFactionComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Look/DabdabaLookSubsystem.h"
#include "Look/DabdabaVehicleLook.h"
#include "Net/DabdabaPlayerController.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "Vehicles/DabdabaTwoWheelerComponent.h"
#include "Vehicles/DabdabaVehicleDamageComponent.h"
#include "Vehicles/DabdabaVehicleDocumentsComponent.h"
#include "Vehicles/DabdabaVehicleFuelComponent.h"
#include "Vehicles/DabdabaVehicleInteractionComponent.h"
#include "World/DabdabaCrowdPedestrian.h"
#include "World/DabdabaCrowdSubsystem.h"
#include "World/DabdabaRoadGraphSubsystem.h"
#include "World/DabdabaTrafficSubsystem.h"
#include "World/DabdabaWeatherSubsystem.h"
#include "World/DabdabaZoneSubsystem.h"

#define LOCTEXT_NAMESPACE "DabdabaVehicle"

namespace
{
	constexpr float PersonKg = 70.f;
	/** A change of speed below this is a bump, not a crash. */
	constexpr float MinCrashDeltaVKmh = 8.f;
	/** Riders come off a two-wheeler above this change of speed. */
	constexpr float ThrowDeltaVKmh = 15.f;
	constexpr float MaxEnterSpeedKmh = 5.f;
	constexpr float MaxExitSpeedKmh = 10.f;
	constexpr float ServerStep = 0.25f;
	constexpr double CmsToKmh = 0.036;
	/** Chaos friction multiplier that behaves like dry tar. */
	constexpr double DryFrictionMultiplier = 2.0;
	constexpr double DryTarMu = 0.85;

	FName SeatSocket(int32 Seat)
	{
		return FName(*FString::Printf(TEXT("Seat_%d"), Seat));
	}
}

// ------------------------------------------------------------------------------------------------- life cycle

ADabdabaVehiclePawn::ADabdabaVehiclePawn(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	bReplicates = true;
	SetReplicatingMovement(true);
	AutoPossessAI = EAutoPossessAI::Disabled;

	GetMesh()->SetNotifyRigidBodyCollision(true);
	GetMesh()->SetCollisionProfileName(TEXT("Vehicle"));
	GetMesh()->SetCollisionResponseToChannel(DabdabaCollision::Interaction, ECR_Block);

	Fuel = CreateDefaultSubobject<UDabdabaVehicleFuelComponent>(TEXT("Fuel"));
	Damage = CreateDefaultSubobject<UDabdabaVehicleDamageComponent>(TEXT("Damage"));
	Documents = CreateDefaultSubobject<UDabdabaVehicleDocumentsComponent>(TEXT("Documents"));
	TwoWheeler = CreateDefaultSubobject<UDabdabaTwoWheelerComponent>(TEXT("TwoWheeler"));

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetMesh());
	CameraBoom->TargetArmLength = 550.f;
	CameraBoom->SocketOffset = FVector(0.0, 0.0, 120.0);
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->bEnableCameraRotationLag = true;
	CameraBoom->bInheritRoll = false;
	CameraBoom->bInheritPitch = false;
	ChaseCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCamera"));
	ChaseCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	CreateDefaultSubobject<UDabdabaVehicleLookComponent>(TEXT("Look"));
}

ADabdabaVehiclePawn* ADabdabaVehiclePawn::SpawnVehicle(UWorld* World, FName RowId, const FString& OwnedId, const FTransform& Transform, const FString& OwnerId)
{
	if (!World || World->GetNetMode() == NM_Client)
	{
		return nullptr;
	}
	if (!FDabdabaVehicleStatics::FindVehicle(World, RowId))
	{
		UE_LOG(LogDabdabaVehicles, Error, TEXT("No vehicle '%s' in the Vehicles table"), *RowId.ToString());
		return nullptr;
	}
	UClass* Class = StaticClass();
	if (const UDabdabaTrafficVisualSet* Visuals = UDabdabaTrafficVisualSet::Load())
	{
		if (const TSoftClassPtr<AActor>* Found = Visuals->PromotedVehicleClasses.Find(RowId))
		{
			UClass* Loaded = Found->LoadSynchronous();
			if (Loaded && Loaded->IsChildOf(StaticClass()))
			{
				Class = Loaded;
			}
		}
	}
	ADabdabaVehiclePawn* Vehicle = World->SpawnActorDeferred<ADabdabaVehiclePawn>(Class, Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (Vehicle)
	{
		Vehicle->VehicleRowId = RowId;
		Vehicle->OwnedVehicleId = OwnedId;
		Vehicle->OwnerCharacterId = OwnerId;
		Vehicle->FinishSpawning(Transform);
	}
	return Vehicle;
}

ADabdabaVehiclePawn* ADabdabaVehiclePawn::FindOwned(const UWorld* World, const FString& OwnedId)
{
	if (World && !OwnedId.IsEmpty())
	{
		for (TActorIterator<ADabdabaVehiclePawn> It(World); It; ++It)
		{
			if (IsValid(*It) && It->OwnedVehicleId == OwnedId)
			{
				return *It;
			}
		}
	}
	return nullptr;
}

void ADabdabaVehiclePawn::SaveCondition()
{
	if (!HasAuthority() || OwnedVehicleId.IsEmpty() || OwnerCharacterId.IsEmpty())
	{
		return;
	}
	const FDabdabaVehicleCondition& Now = Damage->GetExactCondition();
	const TSharedRef<FJsonObject> State = MakeShared<FJsonObject>();
	State->SetNumberField(TEXT("fuel"), Fuel->GetExactUnits());
	TArray<TSharedPtr<FJsonValue>> Panels;
	for (const float Panel : Now.Panels)
	{
		Panels.Add(MakeShared<FJsonValueNumber>(Panel));
	}
	State->SetArrayField(TEXT("panels"), Panels);
	State->SetNumberField(TEXT("engine"), Now.Engine);
	State->SetNumberField(TEXT("radiator"), Now.Radiator);
	State->SetNumberField(TEXT("battery"), Now.Battery);
	State->SetNumberField(TEXT("tyre_wear"), Now.TyreWear);
	State->SetNumberField(TEXT("km_since_service"), Now.KmSinceService);
	State->SetNumberField(TEXT("detached"), Now.DetachedParts);
	State->SetNumberField(TEXT("breakdown"), static_cast<int32>(Now.Breakdown));

	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(OwnerCharacterId);
	Payload->SetStringField(TEXT("vehicle_id"), OwnedVehicleId);
	Payload->SetObjectField(TEXT("condition"), State);
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_vehicle_save"), Payload, FDabdabaRpcComplete::CreateLambda([Id = OwnedVehicleId](const FDabdabaRpcResult& Result)
	{
		UE_CLOG(!Result.bOk, LogDabdabaVehicles, Warning, TEXT("Saving vehicle %s failed: %s"), *Id, *Result.Reason);
	}));
}

void ADabdabaVehiclePawn::RestoreCondition(const FJsonObject& Saved)
{
	double Number = 0.0;
	if (!HasAuthority() || !Saved.TryGetNumberField(TEXT("fuel"), Number))
	{
		return;
	}
	Fuel->SetUnits(static_cast<float>(Number));
	FDabdabaVehicleCondition State;
	const TArray<TSharedPtr<FJsonValue>>* Panels = nullptr;
	if (Saved.TryGetArrayField(TEXT("panels"), Panels))
	{
		for (const TSharedPtr<FJsonValue>& Panel : *Panels)
		{
			double Value = 1.0;
			if (Panel.IsValid())
			{
				Panel->TryGetNumber(Value);
			}
			State.Panels.Add(static_cast<float>(Value));
		}
	}
	const auto Read = [&Saved](const TCHAR* Field, float& Out)
	{
		double Value = 0.0;
		if (Saved.TryGetNumberField(Field, Value))
		{
			Out = static_cast<float>(Value);
		}
	};
	Read(TEXT("engine"), State.Engine);
	Read(TEXT("radiator"), State.Radiator);
	Read(TEXT("battery"), State.Battery);
	Read(TEXT("tyre_wear"), State.TyreWear);
	Read(TEXT("km_since_service"), State.KmSinceService);
	if (Saved.TryGetNumberField(TEXT("detached"), Number))
	{
		State.DetachedParts = static_cast<uint8>(FMath::Clamp(Number, 0.0, 255.0));
	}
	if (Saved.TryGetNumberField(TEXT("breakdown"), Number))
	{
		State.Breakdown = static_cast<EDabdabaBreakdown>(static_cast<uint8>(FMath::Clamp(Number, 0.0, static_cast<double>(EDabdabaBreakdown::OutOfFuel))));
	}
	Damage->Restore(State);
}

void ADabdabaVehiclePawn::CheckAbandoned()
{
	constexpr int32 MinutesUntilGarage = 10;
	bool bOwnerHere = GetOccupantCount() > 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It && !bOwnerHere; ++It)
	{
		const ADabdabaPlayerController* Player = Cast<ADabdabaPlayerController>(It->Get());
		bOwnerHere = Player && DabdabaGameplay::GetCharacterId(Player->GetDabdabaCharacter()) == OwnerCharacterId;
	}
	MinutesAbandoned = bOwnerHere ? 0 : MinutesAbandoned + 1;
	if (MinutesAbandoned >= MinutesUntilGarage)
	{
		Destroy();
	}
}

void ADabdabaVehiclePawn::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	ConfigureFromRow();
}

void ADabdabaVehiclePawn::BeginPlay()
{
	Super::BeginPlay();
	UDabdabaLookSubsystem::SetUpCamera(ChaseCamera, true);
	if (HasAuthority())
	{
		GetMesh()->OnComponentHit.AddDynamic(this, &ADabdabaVehiclePawn::HandleMeshHit);
		if (!OwnedVehicleId.IsEmpty())
		{
			GetWorldTimerManager().SetTimer(AbandonedTimer, this, &ADabdabaVehiclePawn::CheckAbandoned, 60.f, true);
		}
	}
}

void ADabdabaVehiclePawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority())
	{
		SaveCondition();
	}
	if (EndPlayReason == EEndPlayReason::Destroyed)
	{
		if (HasAuthority())
		{
			for (int32 Seat = SeatOccupants.Num() - 1; Seat >= 0; --Seat)
			{
				ExitVehicle(SeatOccupants[Seat], true);
			}
		}
		if (PromotedFrom.IsValid())
		{
			if (UDabdabaTrafficSubsystem* Traffic = GetWorld()->GetSubsystem<UDabdabaTrafficSubsystem>())
			{
				Traffic->SetAgentSuppressed(PromotedFrom, false);
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ADabdabaVehiclePawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADabdabaVehiclePawn, VehicleRowId, COND_InitialOnly);
	DOREPLIFETIME(ADabdabaVehiclePawn, SeatOccupants);
	DOREPLIFETIME(ADabdabaVehiclePawn, OwnedVehicleId);
	DOREPLIFETIME(ADabdabaVehiclePawn, bLocked);
	DOREPLIFETIME(ADabdabaVehiclePawn, bLPlate);
	DOREPLIFETIME(ADabdabaVehiclePawn, bTippedOver);
	DOREPLIFETIME(ADabdabaVehiclePawn, Indicator);
	DOREPLIFETIME(ADabdabaVehiclePawn, bAutomaticGears);
	DOREPLIFETIME(ADabdabaVehiclePawn, PromotedFrom);
}

UChaosWheeledVehicleMovementComponent* ADabdabaVehiclePawn::GetWheeledMovement() const
{
	return Cast<UChaosWheeledVehicleMovementComponent>(GetVehicleMovementComponent());
}

const FDabdabaVehicleRow* ADabdabaVehiclePawn::GetRow() const
{
	return FDabdabaVehicleStatics::FindVehicle(this, VehicleRowId);
}

int32 ADabdabaVehiclePawn::GetPhysicalSeats() const
{
	// People squeeze a third onto a bike and a fifth into an auto. The law and the physics both answer.
	return RatedSeats + (FDabdabaVehicleStatics::IsEnclosed(Setup.Class) ? 0 : 1);
}

void ADabdabaVehiclePawn::ConfigureFromRow()
{
	const FDabdabaVehicleRow* Row = GetRow();
	if (!Row || ConfiguredRowId == VehicleRowId)
	{
		if (!Row)
		{
			UE_LOG(LogDabdabaVehicles, Warning, TEXT("%s: no data row '%s'"), *GetName(), *VehicleRowId.ToString());
		}
		return;
	}
	const FDabdabaVehiclePhysicsRow& Physics = FDabdabaVehicleStatics::FindPhysics(this, VehicleRowId);
	Setup = FDabdabaVehicleSetup::Build(*Row, Physics);
	const FString Problem = Setup.Validate();
	if (!Problem.IsEmpty())
	{
		UE_LOG(LogDabdabaVehicles, Error, TEXT("Vehicle '%s' has bad data: %s"), *VehicleRowId.ToString(), *Problem);
		return;
	}
	ConfiguredRowId = VehicleRowId;
	RatedSeats = FMath::Max(1, Row->Seats);
	if (HasAuthority())
	{
		SeatOccupants.SetNum(GetPhysicalSeats());
	}

	Fuel->Configure(*Row, Physics, 0.75f);
	Damage->Configure(*Row, Physics, FDabdabaVehicleStatics::FindBreakdown(this, Setup.Class));
	TwoWheeler->Configure(*Row, Physics);

	UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	if (!Movement)
	{
		return;
	}
	Setup.ApplyTo(*Movement, bAutomaticGears);
	if (GetMesh()->GetSkeletalMeshAsset())
	{
		Movement->RecreatePhysicsState();
		Setup.ApplyToWheels(*Movement);
	}
	else
	{
		UE_LOG(LogDabdabaVehicles, Warning, TEXT("%s (%s) has no mesh, so it cannot drive: set its Blueprint in DA_TrafficVisuals (docs/manual/WS-E.md)"), *GetName(), *VehicleRowId.ToString());
	}
	AppliedGrip = -1.f;
	AppliedPower = -1.f;
}

void ADabdabaVehiclePawn::OnRep_VehicleRowId()
{
	ConfigureFromRow();
}

// ------------------------------------------------------------------------------------------------- readings

TArray<ADabdabaCharacter*> ADabdabaVehiclePawn::GetPassengers() const
{
	TArray<ADabdabaCharacter*> Passengers;
	for (int32 Seat = 1; Seat < SeatOccupants.Num(); ++Seat)
	{
		if (IsValid(SeatOccupants[Seat]))
		{
			Passengers.Add(SeatOccupants[Seat]);
		}
	}
	return Passengers;
}

int32 ADabdabaVehiclePawn::GetOccupantCount() const
{
	return GetPassengers().Num() + (IsValid(GetDriver()) ? 1 : 0);
}

int32 ADabdabaVehiclePawn::GetSeatOf(const ADabdabaCharacter* Character) const
{
	return Character ? SeatOccupants.IndexOfByPredicate([Character](const TObjectPtr<ADabdabaCharacter>& Occupant) { return Occupant == Character; }) : INDEX_NONE;
}

int32 ADabdabaVehiclePawn::FindFreeSeat(bool bPreferDriver) const
{
	for (int32 Seat = bPreferDriver ? 0 : 1; Seat < SeatOccupants.Num(); ++Seat)
	{
		if (!IsValid(SeatOccupants[Seat]))
		{
			return Seat;
		}
	}
	return INDEX_NONE;
}

float ADabdabaVehiclePawn::GetSpeedKmh() const
{
	return static_cast<float>(GetVelocity().Size() * CmsToKmh);
}

int32 ADabdabaVehiclePawn::GetGear() const
{
	const UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	return Movement ? Movement->GetCurrentGear() : 0;
}

float ADabdabaVehiclePawn::GetFuelLitres() const
{
	return Fuel->GetUnits();
}

bool ADabdabaVehiclePawn::IsBrokenDown() const
{
	return Damage->GetBreakdown() != EDabdabaBreakdown::None || Fuel->IsEmpty() || bTippedOver;
}

APlayerController* ADabdabaVehiclePawn::GetDriverController() const
{
	return Cast<APlayerController>(GetController());
}

EDabdabaVehiclePanel ADabdabaVehiclePawn::PanelAt(const FVector& WorldLocation) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldLocation);
	const FBoxSphereBounds Bounds = GetMesh()->CalcBounds(FTransform::Identity);
	const FVector Extent = Bounds.BoxExtent.ComponentMax(FVector(30.0));
	const FVector Share = (Local - Bounds.Origin) / Extent;
	if (Share.Z > 0.85)
	{
		return EDabdabaVehiclePanel::Roof;
	}
	if (FMath::Abs(Share.X) >= FMath::Abs(Share.Y))
	{
		return Share.X >= 0.0 ? EDabdabaVehiclePanel::Front : EDabdabaVehiclePanel::Rear;
	}
	return Share.Y >= 0.0 ? EDabdabaVehiclePanel::Right : EDabdabaVehiclePanel::Left;
}

// ------------------------------------------------------------------------------------------------- tick

void ADabdabaVehiclePawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	VelocityBeforeHit = GetVelocity();
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		UpdateDriverInput(DeltaSeconds);
	}
	RoadCheckSeconds -= DeltaSeconds;
	if (RoadCheckSeconds <= 0.f)
	{
		RoadCheckSeconds = ServerStep;
		UpdateRoad(ServerStep);
	}
	UpdatePower();
	if (HasAuthority())
	{
		UpdateTipOver(DeltaSeconds);
		StepDistanceKm += static_cast<float>(VelocityBeforeHit.Size() * DeltaSeconds / 100000.0);
		ServerStepSeconds += DeltaSeconds;
		if (ServerStepSeconds >= ServerStep)
		{
			UpdateServer(ServerStepSeconds);
			ServerStepSeconds = 0.f;
			StepDistanceKm = 0.f;
		}
	}
}

void ADabdabaVehiclePawn::UpdateDriverInput(float DeltaSeconds)
{
	UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	if (!Movement)
	{
		return;
	}
	const double Strength = dabdaba::rules::AssistStrength(static_cast<int32>(AssistLevel));
	const FVector Velocity = GetVelocity();
	const double ForwardMs = FVector::DotProduct(Velocity, GetActorForwardVector()) / 100.0;
	const double SideMs = FVector::DotProduct(Velocity, GetActorRightVector()) / 100.0;
	const float SpeedKmh = GetSpeedKmh();

	// Wheel slip from the driven wheels, for traction and brake help.
	double DrivenSlip = 0.0;
	double BrakeSlip = 0.0;
	if (ForwardMs > 2.0)
	{
		for (int32 Index = 0; Index < Movement->Wheels.Num() && Index < Setup.Wheels.Num(); ++Index)
		{
			if (const UChaosVehicleWheel* Wheel = Movement->Wheels[Index])
			{
				const double WheelMs = Wheel->GetWheelAngularVelocity() * Setup.WheelRadiusCm / 100.0;
				if (Setup.Wheels[Index].bDriven)
				{
					DrivenSlip = FMath::Max(DrivenSlip, WheelMs / ForwardMs - 1.0);
				}
				BrakeSlip = FMath::Max(BrakeSlip, 1.0 - WheelMs / ForwardMs);
			}
		}
	}
	// Sideways slip angle (positive when the rear has stepped out to the right) stands for the yaw error.
	const double SlipAngle = ForwardMs > 3.0 ? FMath::Atan2(SideMs, ForwardMs) : 0.0;

	float Throttle = static_cast<float>(dabdaba::rules::TractionControlThrottle(RequestedThrottle, DrivenSlip, Strength));
	const ADabdabaCharacter* Driver = GetDriver();
	const bool bDriverFit = IsValid(Driver) && !Driver->IsDowned();
	if (!bDriverFit)
	{
		Throttle = 0.f;
	}
	Movement->SetThrottleInput(Throttle);
	Movement->SetBrakeInput(static_cast<float>(dabdaba::rules::BrakeHelp(RequestedBrake, BrakeSlip, Setup.bAbs, Strength)));
	const float Steer = static_cast<float>(dabdaba::rules::SteeringHelp(bDriverFit ? RequestedSteer : 0.f, SpeedKmh, SlipAngle, Strength));
	Movement->SetSteeringInput(FMath::Clamp(Steer + TwoWheeler->GetSteerBias(), -1.f, 1.f));
}

void ADabdabaVehiclePawn::UpdateRoad(float DeltaSeconds)
{
	const UWorld* World = GetWorld();
	const FVector Location = GetActorLocation();
	FName SurfaceId(TEXT("tar"));
	if (UDabdabaRoadGraphSubsystem* Roads = World->GetSubsystem<UDabdabaRoadGraphSubsystem>())
	{
		const FDabdabaLaneHit Lane = Roads->FindNearestLane(Location, 1500.f);
		if (Lane.IsValid())
		{
			SurfaceId = Lane.Lane->Surface;
		}
		else if (const UDabdabaZoneSubsystem* Zones = World->GetSubsystem<UDabdabaZoneSubsystem>())
		{
			const FDabdabaTrafficZoneRow* Zone = Zones->GetTrafficRow(Zones->GetZoneAt(Location));
			SurfaceId = Zone ? Zone->Surface : SurfaceId;
		}
	}
	const FDabdabaSurfaceRow& Surface = FDabdabaVehicleStatics::FindSurface(this, SurfaceId);
	SurfacePunctureRisk = Surface.PunctureRisk;
	dabdaba::rules::FSurfaceGrip Grip;
	Grip.DryMu = Surface.DryMu;
	Grip.WetMu = Surface.WetMu;
	const UDabdabaWeatherSubsystem* Weather = World->GetSubsystem<UDabdabaWeatherSubsystem>();
	const double Wetness = Weather ? Weather->GetWetness() : 0.0;
	const double Water = Weather ? Weather->GetWaterDepthAt(Location) : 0.0;
	TyreGrip = dabdaba::rules::TyreGrip(Grip, Wetness, Damage->GetCondition().TyreWear, Water, GetSpeedKmh());
	if (Damage->GetBreakdown() == EDabdabaBreakdown::Puncture)
	{
		TyreGrip *= 0.6;
	}
	UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	if (Movement && GetMesh()->GetSkeletalMeshAsset() && FMath::Abs(AppliedGrip - TyreGrip) > 0.02)
	{
		AppliedGrip = static_cast<float>(TyreGrip);
		for (int32 Index = 0; Index < Setup.Wheels.Num(); ++Index)
		{
			Movement->SetWheelFrictionMultiplier(Index, static_cast<float>(DryFrictionMultiplier * TyreGrip / DryTarMu));
		}
	}
}

void ADabdabaVehiclePawn::UpdatePower()
{
	const bool bDown = bTippedOver || TwoWheeler->IsFallen() || Fuel->IsEmpty() || !IsValid(GetDriver());
	const float Power = bDown ? 0.f : Damage->GetPowerFactor();
	UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	if (Movement && GetMesh()->GetSkeletalMeshAsset() && FMath::Abs(Power - AppliedPower) > 0.01f)
	{
		AppliedPower = Power;
		Movement->SetMaxEngineTorque(Setup.MaxTorqueNm * Power);
	}
}

void ADabdabaVehiclePawn::UpdateServer(float DeltaSeconds)
{
	ADabdabaCharacter* Driver = GetDriver();
	const bool bEngineOn = IsValid(Driver) && !Fuel->IsEmpty() && Damage->GetPowerFactor() > 0.f;
	const UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	const float Load = bEngineOn && Movement ? FMath::Clamp(Movement->GetThrottleInput(), 0.f, 1.f) : 0.f;
	const UDabdabaWeatherSubsystem* Weather = GetWorld()->GetSubsystem<UDabdabaWeatherSubsystem>();

	if (bEngineOn)
	{
		Fuel->Consume(StepDistanceKm, Load, GetOccupantCount() * PersonKg, DeltaSeconds);
		if (Weather && Weather->ShouldStallVehicle(GetActorLocation(), FDabdabaVehicleStatics::FindPhysics(this, VehicleRowId).WadingDepthM))
		{
			Damage->NotifyWaterlogged();
		}
	}
	if (Fuel->IsEmpty() && Damage->GetBreakdown() == EDabdabaBreakdown::None)
	{
		Damage->SetBreakdown(EDabdabaBreakdown::OutOfFuel);
	}
	else if (!Fuel->IsEmpty() && Damage->GetBreakdown() == EDabdabaBreakdown::OutOfFuel)
	{
		Damage->SetBreakdown(EDabdabaBreakdown::None);
	}
	Damage->Advance(StepDistanceKm, Load, GetSpeedKmh(), DeltaSeconds, Weather ? Weather->GetTemperatureC() : 30.f, SurfacePunctureRisk, bEngineOn);

	const double Now = GetWorld()->GetTimeSeconds();
	for (auto It = RecentlyHit.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid() || Now - It->Value > 2.0)
		{
			It.RemoveCurrent();
		}
	}
}

void ADabdabaVehiclePawn::UpdateTipOver(float DeltaSeconds)
{
	USkeletalMeshComponent* Body = GetMesh();
	const FDabdabaVehicleRow* Row = GetRow();
	if (bTippedOver || !Row || !Body->IsSimulatingPhysics() || Setup.Class == EDabdabaVehicleClass::TwoWheeler)
	{
		return;
	}
	const double YawRate = Body->GetPhysicsAngularVelocityInRadians().Z;
	const double SpeedMs = VelocityBeforeHit.Size2D() / 100.0;
	bool bTips = false;
	if (Row->TipOverLateralG > 0.f)
	{
		dabdaba::rules::FTipOverInput Input;
		Input.BaseThresholdG = Row->TipOverLateralG;
		Input.Seats = RatedSeats;
		Input.Occupants = GetOccupantCount();
		Input.KerbMassKg = Row->MassKg;
		Input.PersonMassKg = PersonKg;
		const double Threshold = dabdaba::rules::TipOverThresholdG(Input);
		const double Lateral = FMath::Abs(SpeedMs * YawRate) / dabdaba::rules::GravityMs2;
		SecondsAboveTip = Lateral > Threshold ? SecondsAboveTip + DeltaSeconds : 0.f;
		bTips = dabdaba::rules::ShouldTipOver(Lateral, Threshold, SecondsAboveTip);
	}
	const bool bOnItsSide = GetActorUpVector().Z < 0.35;
	if (!bTips && !bOnItsSide)
	{
		return;
	}
	const float SpeedKmh = GetSpeedKmh();
	if (bTips)
	{
		// It rolls outwards: a right turn (positive yaw) lifts the right wheels, which is a spin about +X.
		Body->SetPhysicsAngularVelocityInRadians(GetActorForwardVector() * FMath::Sign(YawRate) * 3.0, true);
	}
	bTippedOver = true;
	SecondsAboveTip = 0.f;
	if (FDabdabaVehicleStatics::IsEnclosed(Setup.Class))
	{
		FDabdabaCrashInfo Crash;
		Crash.DeltaVKmh = SpeedKmh * 0.5f;
		Crash.SpeedKmh = SpeedKmh;
		Crash.Location = GetActorLocation();
		Crash.Panel = EDabdabaVehiclePanel::Roof;
		HandleCrash(Crash);
	}
	else
	{
		ThrowRiders(SpeedKmh);
	}
}

// ------------------------------------------------------------------------------------------------- crashes (server)

void ADabdabaVehiclePawn::HandleMeshHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (OtherActor == this || GetSeatOf(Cast<ADabdabaCharacter>(OtherActor)) != INDEX_NONE)
	{
		return;
	}
	const float SpeedKmh = static_cast<float>(VelocityBeforeHit.Size() * CmsToKmh);
	ADabdabaCharacter* Person = Cast<ADabdabaCharacter>(OtherActor);
	ADabdabaCrowdPedestrian* Pedestrian = Cast<ADabdabaCrowdPedestrian>(OtherActor);
	if (Person || Pedestrian)
	{
		// Only the speed towards the person counts: somebody walking into a parked car is not struck.
		const FVector Towards = (OtherActor->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		const float Closing = static_cast<float>(FVector::DotProduct(VelocityBeforeHit, Towards) * CmsToKmh);
		if (Closing < 8.f || RecentlyHit.Contains(OtherActor))
		{
			return;
		}
		RecentlyHit.Add(OtherActor, Now);
		if (Person)
		{
			HitPerson(Person, Hit.ImpactPoint, Closing);
			return;
		}
		UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
		ADabdabaCharacter* Driver = GetDriver();
		if (Pedestrian->CanBeDamaged() && Closing >= 15.f && (!Law || Law->CanPlayerHarm(Driver, Pedestrian)))
		{
			Pedestrian->KnockDown(VelocityBeforeHit * 0.5);
			if (Law && Driver)
			{
				Law->ReportCrime(Driver, TEXT("assault"), Hit.ImpactPoint, Pedestrian);
			}
		}
		return;
	}

	const double Mass = FMath::Max(1.0, static_cast<double>(GetMesh()->GetMass()));
	const float DeltaV = static_cast<float>(FMath::Min(NormalImpulse.Size() / Mass, VelocityBeforeHit.Size() + (OtherActor ? OtherActor->GetVelocity().Size() : 0.0) + 300.0) * CmsToKmh);
	if (DeltaV < MinCrashDeltaVKmh || Now - LastCrashSeconds < 0.5)
	{
		return;
	}
	LastCrashSeconds = Now;
	FDabdabaCrashInfo Crash;
	Crash.DeltaVKmh = DeltaV;
	Crash.SpeedKmh = SpeedKmh;
	Crash.Location = Hit.ImpactPoint;
	Crash.Panel = PanelAt(Hit.ImpactPoint);
	Crash.OtherActor = OtherActor;
	if (const ADabdabaVehiclePawn* Other = Cast<ADabdabaVehiclePawn>(OtherActor))
	{
		const FVector Towards = (Other->GetActorLocation() - GetActorLocation()).GetSafeNormal();
		const double Own = FVector::DotProduct(VelocityBeforeHit, Towards) * CmsToKmh;
		const double Theirs = -FVector::DotProduct(Other->VelocityBeforeHit, Towards) * CmsToKmh;
		if (dabdaba::rules::IsOtherAtFault(Own, Theirs))
		{
			Crash.AtFault = Other->GetDriver();
		}
	}
	HandleCrash(Crash);
}

void ADabdabaVehiclePawn::HandleCrash(const FDabdabaCrashInfo& Crash)
{
	if (!HasAuthority())
	{
		return;
	}
	// A player may not wreck the vehicle of somebody they may not hurt (new players, safe zones, history sessions).
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	const APawn* AtFault = Crash.AtFault.Get();
	ADabdabaCharacter* Driver = GetDriver();
	const bool bMayDamage = CanBeDamaged() && (!Law || !Driver || Law->CanPlayerHarm(AtFault ? AtFault : Driver, Driver));
	if (bMayDamage)
	{
		Damage->ApplyCrash(Crash);
	}
	HurtOccupants(Crash);
	OnCrash.Broadcast(Crash);
	if (Setup.Class == EDabdabaVehicleClass::TwoWheeler && Crash.DeltaVKmh >= ThrowDeltaVKmh)
	{
		// The crash already hurt them; the fall adds the slide along the road at what speed is left.
		TwoWheeler->Fall(FMath::Max(0.f, Crash.SpeedKmh - Crash.DeltaVKmh));
	}
}

void ADabdabaVehiclePawn::HurtOccupants(const FDabdabaCrashInfo& Crash)
{
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	const ADabdabaCharacter* Driver = GetDriver();
	const bool bEnclosed = FDabdabaVehicleStatics::IsEnclosed(Setup.Class);
	const TArray<TObjectPtr<ADabdabaCharacter>> Aboard = SeatOccupants;
	for (ADabdabaCharacter* Occupant : Aboard)
	{
		if (!IsValid(Occupant) || !Occupant->CanBeDamaged() || Occupant->IsDowned())
		{
			continue;
		}
		// The other driver when they caused it, otherwise this vehicle's own driver answers for the passengers.
		const APawn* Cause = Crash.AtFault.IsValid() ? Crash.AtFault.Get() : Driver;
		if (Law && !Law->CanPlayerHarm(Cause, Occupant))
		{
			continue;
		}
		Occupant->GetInjuries()->ApplyCrashInjuries(Crash.DeltaVKmh, bEnclosed);
	}
}

void ADabdabaVehiclePawn::HitPerson(ADabdabaCharacter* Victim, const FVector& Location, float SpeedKmh)
{
	UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	ADabdabaCharacter* Driver = GetDriver();
	if (!Law || !Victim->CanBeDamaged() || !Law->CanPlayerHarm(Driver, Victim))
	{
		return;
	}
	const bool bFromLeft = FVector::DotProduct(Location - Victim->GetActorLocation(), Victim->GetActorRightVector()) < 0.0;
	bool bHurt = false;
	for (const dabdaba::rules::FInjuryHit& Hit : dabdaba::rules::PedestrianStrikeInjuries(SpeedKmh, bFromLeft))
	{
		FDabdabaDamageEvent Event;
		// The rules enum lists the parts in the same order as Core's.
		Event.BodyPart = static_cast<EDabdabaBodyPart>(Hit.Part);
		Event.Kind = EDabdabaDamageKind::Crash;
		Event.Damage = static_cast<float>(Hit.Damage);
		Event.BleedChance = static_cast<float>(Hit.BleedChance);
		Event.FractureChance = static_cast<float>(Hit.FractureChance);
		Event.Instigator = Driver ? static_cast<AActor*>(Driver) : this;
		Event.SourceId = VehicleRowId;
		Event.HitLocation = Location;
		bHurt |= Law->DealDamage(Driver, Victim, Event);
	}
	if (!bHurt)
	{
		return;
	}
	Victim->LaunchCharacter(VelocityBeforeHit * 0.6 + FVector(0.0, 0.0, 150.0), true, true);
	if (Driver)
	{
		Law->ReportCrime(Driver, TEXT("assault"), Location, Victim);
		if (Victim->IsDowned())
		{
			Law->HandlePlayerDowned(Driver, Victim);
		}
	}
}

void ADabdabaVehiclePawn::ThrowRiders(float SpeedKmh)
{
	if (!HasAuthority())
	{
		return;
	}
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	const ADabdabaCharacter* Driver = GetDriver();
	const TArray<TObjectPtr<ADabdabaCharacter>> Aboard = SeatOccupants;
	// Passengers first, so the driver is still known when asking whether the driver may have hurt them.
	for (int32 Seat = Aboard.Num() - 1; Seat >= 0; --Seat)
	{
		ADabdabaCharacter* Rider = Aboard[Seat];
		if (!IsValid(Rider))
		{
			continue;
		}
		const bool bMayHurt = Rider->CanBeDamaged() && (!Law || Law->CanPlayerHarm(Driver, Rider));
		ExitVehicle(Rider, true);
		if (bMayHurt && SpeedKmh > 0.f)
		{
			Rider->GetInjuries()->ApplyCrashInjuries(SpeedKmh, false);
		}
		Rider->LaunchCharacter(VelocityBeforeHit * 0.5, true, true);
	}
}

// ------------------------------------------------------------------------------------------------- seats (server)

bool ADabdabaVehiclePawn::IsAuthorisedDriver(const ADabdabaCharacter* Character) const
{
	if (PromotedFrom.IsValid())
	{
		return false;
	}
	if (OwnerCharacterId.IsEmpty() || DabdabaGameplay::GetCharacterId(Character) == OwnerCharacterId)
	{
		return true;
	}
	// The owner sits in it: they are letting a friend drive.
	for (const ADabdabaCharacter* Passenger : GetPassengers())
	{
		if (DabdabaGameplay::GetCharacterId(Passenger) == OwnerCharacterId)
		{
			return true;
		}
	}
	return false;
}

bool ADabdabaVehiclePawn::SetLocked(const ADabdabaCharacter* By, bool bNewLocked)
{
	if (!HasAuthority() || OwnerCharacterId.IsEmpty() || DabdabaGameplay::GetCharacterId(By) != OwnerCharacterId)
	{
		return false;
	}
	bLocked = bNewLocked;
	return true;
}

bool ADabdabaVehiclePawn::EnterVehicle(ADabdabaCharacter* Character, int32 Seat, FText& OutReason)
{
	const FDabdabaVehicleRow* Row = GetRow();
	if (!HasAuthority() || !Row || !IsValid(Character) || Character->GetCurrentVehicle() || Character->IsDowned() || !SeatOccupants.IsValidIndex(Seat))
	{
		OutReason = LOCTEXT("NotNow", "You cannot get in right now.");
		return false;
	}
	FVector Closest;
	const float Distance = GetMesh()->GetClosestPointOnCollision(Character->GetActorLocation(), Closest);
	const double Gap = Distance >= 0.f ? Distance : FVector::Dist(Character->GetActorLocation(), GetActorLocation());
	if (Gap > ReachCm)
	{
		OutReason = LOCTEXT("TooFar", "Go closer to the vehicle.");
		return false;
	}
	if (GetSpeedKmh() > MaxEnterSpeedKmh)
	{
		OutReason = LOCTEXT("Moving", "Wait until it stops.");
		return false;
	}
	if (IsValid(SeatOccupants[Seat]))
	{
		OutReason = LOCTEXT("Taken", "That seat is taken.");
		return false;
	}
	const bool bAuthorised = IsAuthorisedDriver(Character);
	if (bLocked && !bAuthorised)
	{
		OutReason = LOCTEXT("Locked", "It is locked.");
		return false;
	}
	const UAbilitySystemComponent* Abilities = Character->GetDabdabaAbilitySystem();
	if (Setup.Class == EDabdabaVehicleClass::TwoWheeler && Abilities && Abilities->HasMatchingGameplayTag(DabdabaTags::Injury_Fracture_Leg))
	{
		OutReason = LOCTEXT("BrokenLeg", "You cannot ride with a broken leg. See a doctor.");
		return false;
	}
	const bool bDriverSeat = Seat == 0;
	if (bDriverSeat)
	{
		if (!Row->FactionOnly.IsEmpty())
		{
			const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(Character);
			if (!Faction || UDabdabaFactionComponent::FactionId(Faction->GetFaction()) != Row->FactionOnly || !Faction->IsOnDuty())
			{
				OutReason = LOCTEXT("Faction", "Only its own crew on duty may drive this.");
				return false;
			}
		}
		else if (!Row->bPlayerDrivable)
		{
			OutReason = LOCTEXT("NotDrivable", "You cannot drive this.");
			return false;
		}
		if (TwoWheeler->IsFallen())
		{
			TwoWheeler->StandUp();
		}
		if (bTippedOver)
		{
			OutReason = LOCTEXT("Tipped", "Turn it back onto its wheels first.");
			return false;
		}
	}

	bChangingSeats = true;
	AController* Rider = Character->GetOwningController();
	ADabdabaCharacter* OldDriver = GetDriver();
	SeatOccupants[Seat] = Character;
	Character->OnVehicleChanged.AddUniqueDynamic(this, &ADabdabaVehiclePawn::HandleOccupantVehicleChanged);
	Character->SetCurrentVehicle(this);
	AttachOccupant(Character, Seat);
	if (bDriverSeat && Rider)
	{
		Rider->Possess(this);
	}
	bChangingSeats = false;

	if (UDabdabaEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UDabdabaEvidenceSubsystem>())
	{
		Evidence->RecordFingerprint(Character, this);
	}
	const ADabdabaPlayerState* RiderState = DabdabaGameplay::GetDabdabaPlayerState(Character);
	const APlayerController* RiderController = RiderState ? RiderState->GetPlayerController() : nullptr;
	if (UDabdabaVehicleInteractionComponent* Interaction = RiderController ? RiderController->FindComponentByClass<UDabdabaVehicleInteractionComponent>() : nullptr)
	{
		Interaction->ApplyFuelReward();
	}
	if (bDriverSeat)
	{
		if (!bAuthorised)
		{
			if (UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>())
			{
				Law->ReportCrime(Character, TEXT("vehicle_theft"), GetActorLocation(), this);
			}
		}
		if (!Damage->TryStart())
		{
			DabdabaGameplay::Notify(Character, TEXT("map"), LOCTEXT("WontStart", "It will not start"), LOCTEXT("CallMechanic", "Call a mechanic or have it towed to a garage."));
		}
		LastKnownDriver = Character;
		OnDriverChanged.Broadcast(Character, OldDriver);
	}
	ForceNetUpdate();
	return true;
}

void ADabdabaVehiclePawn::AttachOccupant(ADabdabaCharacter* Character, int32 Seat)
{
	const FName Socket = SeatSocket(Seat);
	const bool bHasSocket = GetMesh()->DoesSocketExist(Socket);
	Character->AttachToComponent(GetMesh(), FAttachmentTransformRules(EAttachmentRule::SnapToTarget, EAttachmentRule::SnapToTarget, EAttachmentRule::KeepWorld, false), bHasSocket ? Socket : NAME_None);
	if (!bHasSocket)
	{
		// Seats in two rows from the front right, the Indian driving side.
		const bool bTwoWheeler = Setup.Class == EDabdabaVehicleClass::TwoWheeler;
		const double X = bTwoWheeler ? -40.0 * Seat : (Seat < 2 ? 20.0 : -70.0);
		const double Y = bTwoWheeler ? 0.0 : (Seat % 2 == 0 ? 40.0 : -40.0);
		Character->SetActorRelativeLocation(FVector(X, Y, 100.0));
	}
}

FVector ADabdabaVehiclePawn::FindExitLocation(const ADabdabaCharacter* Character, int32 Seat) const
{
	const FBoxSphereBounds Bounds = GetMesh()->CalcBounds(GetMesh()->GetComponentTransform());
	const double Side = FMath::Max(80.0, FMath::Min(Bounds.BoxExtent.X, Bounds.BoxExtent.Y)) + 60.0;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, GetActorForwardVector().GetSafeNormal2D()).GetSafeNormal();
	const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	const FVector Centre = GetActorLocation();
	const double FirstSide = Seat % 2 == 0 ? 1.0 : -1.0;
	const FVector Candidates[] = {Centre + Right * FirstSide * Side, Centre - Right * FirstSide * Side, Centre - Forward * (Side + 150.0), Centre + Forward * (Side + 150.0)};
	float Radius = 34.f;
	float HalfHeight = 88.f;
	if (const UCapsuleComponent* Capsule = Character->GetCapsuleComponent())
	{
		Capsule->GetScaledCapsuleSize(Radius, HalfHeight);
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaVehicleExit), false, this);
	Params.AddIgnoredActor(Character);
	for (const FVector& Candidate : Candidates)
	{
		FHitResult Ground;
		const FVector Top = Candidate + FVector(0.0, 0.0, 150.0);
		if (!GetWorld()->LineTraceSingleByChannel(Ground, Top, Candidate - FVector(0.0, 0.0, 400.0), ECC_Pawn, Params))
		{
			continue;
		}
		const FVector Stand = Ground.ImpactPoint + FVector(0.0, 0.0, HalfHeight + 3.0);
		if (!GetWorld()->OverlapBlockingTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, HalfHeight), Params))
		{
			return Stand;
		}
	}
	// Boxed in on every side: out through the top is better than into a wall.
	return Centre + FVector(0.0, 0.0, Bounds.BoxExtent.Z + HalfHeight + 20.0);
}

bool ADabdabaVehiclePawn::ExitVehicle(ADabdabaCharacter* Character, bool bForced)
{
	const int32 Seat = GetSeatOf(Character);
	if (!HasAuthority() || Seat == INDEX_NONE || (!bForced && GetSpeedKmh() > MaxExitSpeedKmh))
	{
		return false;
	}
	bChangingSeats = true;
	const FVector Location = FindExitLocation(Character, Seat);
	const FRotator Rotation(0.0, GetActorRotation().Yaw, 0.0);
	AController* DriverController = Seat == 0 ? GetController() : nullptr;
	Character->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Character->SetCurrentVehicle(nullptr);
	ReleaseSeat(Seat);
	Character->TeleportTo(Location, Rotation, false, true);
	if (DriverController)
	{
		DriverController->Possess(Character);
	}
	bChangingSeats = false;
	ForceNetUpdate();
	return true;
}

void ADabdabaVehiclePawn::ReleaseSeat(int32 Seat)
{
	ADabdabaCharacter* Leaving = SeatOccupants[Seat];
	SeatOccupants[Seat] = nullptr;
	if (Leaving)
	{
		Leaving->OnVehicleChanged.RemoveDynamic(this, &ADabdabaVehiclePawn::HandleOccupantVehicleChanged);
	}
	if (Seat == 0)
	{
		if (UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement())
		{
			Movement->SetThrottleInput(0.f);
			Movement->SetSteeringInput(0.f);
			Movement->SetHandbrakeInput(GetSpeedKmh() < MaxExitSpeedKmh);
		}
		LastKnownDriver.Reset();
		SaveCondition();
		OnDriverChanged.Broadcast(nullptr, Leaving);
	}
}

void ADabdabaVehiclePawn::HandleOccupantVehicleChanged(ADabdabaCharacter* Character, AActor* NewVehicle)
{
	// The hospital, jail or a disconnect took somebody out without asking the vehicle.
	const int32 Seat = GetSeatOf(Character);
	if (bChangingSeats || NewVehicle == this || Seat == INDEX_NONE)
	{
		return;
	}
	ReleaseSeat(Seat);
	if (Seat == 0)
	{
		const TWeakObjectPtr<ADabdabaCharacter> WeakCharacter = Character;
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, WeakCharacter]()
		{
			// Whoever took them out normally possesses the body; if not, the player must not stay in an empty car.
			if (GetController() && WeakCharacter.IsValid() && !WeakCharacter->GetController() && !GetDriver())
			{
				GetController()->Possess(WeakCharacter.Get());
			}
		}));
	}
}

void ADabdabaVehiclePawn::OnRep_Seats()
{
	ADabdabaCharacter* Driver = GetDriver();
	if (Driver != LastKnownDriver.Get())
	{
		ADabdabaCharacter* OldDriver = LastKnownDriver.Get();
		LastKnownDriver = Driver;
		OnDriverChanged.Broadcast(Driver, OldDriver);
	}
}

void ADabdabaVehiclePawn::SetPromotedFrom(const FDabdabaTrafficAgentRef& Ref)
{
	PromotedFrom = Ref;
	if (GetNetMode() != NM_DedicatedServer)
	{
		OnRep_PromotedFrom();
	}
}

void ADabdabaVehiclePawn::OnRep_PromotedFrom()
{
	if (UDabdabaTrafficSubsystem* Traffic = GetWorld()->GetSubsystem<UDabdabaTrafficSubsystem>())
	{
		Traffic->SetAgentSuppressed(PromotedFrom, true);
	}
}

bool ADabdabaVehiclePawn::SetUpright(const ADabdabaCharacter* By)
{
	if (!HasAuthority() || !IsValid(By) || By->IsDowned() || By->GetCurrentVehicle() || FVector::Dist(By->GetActorLocation(), GetActorLocation()) > ReachCm * 2.0)
	{
		return false;
	}
	if (TwoWheeler->IsFallen())
	{
		TwoWheeler->StandUp();
		return true;
	}
	if (!bTippedOver)
	{
		return false;
	}
	bTippedOver = false;
	SetActorLocationAndRotation(GetActorLocation() + FVector(0.0, 0.0, 80.0), FRotator(0.0, GetActorRotation().Yaw, 0.0), false, nullptr, ETeleportType::ResetPhysics);
	ForceNetUpdate();
	return true;
}

void ADabdabaVehiclePawn::ApplyRepair(FName RepairKind)
{
	if (HasAuthority())
	{
		Damage->ApplyRepair(RepairKind);
	}
}

// ------------------------------------------------------------------------------------------------- controls

void ADabdabaVehiclePawn::PawnClientRestart()
{
	Super::PawnClientRestart();
	const APlayerController* PC = GetDriverController();
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (Input && InputMapping)
	{
		Input->AddMappingContext(InputMapping, 1);
	}
}

void ADabdabaVehiclePawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	RequestedThrottle = RequestedBrake = RequestedSteer = 0.f;
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		return;
	}
	auto BindAxis = [this, Input](UInputAction* Action, void (ADabdabaVehiclePawn::*Setter)(float))
	{
		if (Action)
		{
			Input->BindActionValueLambda(Action, ETriggerEvent::Triggered, [this, Setter](const FInputActionValue& Value) { (this->*Setter)(Value.Get<float>()); });
			Input->BindActionValueLambda(Action, ETriggerEvent::Completed, [this, Setter](const FInputActionValue&) { (this->*Setter)(0.f); });
		}
	};
	BindAxis(ThrottleAction, &ADabdabaVehiclePawn::SetThrottleInput);
	BindAxis(BrakeAction, &ADabdabaVehiclePawn::SetBrakeInput);
	BindAxis(SteerAction, &ADabdabaVehiclePawn::SetSteeringInput);
	if (HandbrakeAction)
	{
		Input->BindActionValueLambda(HandbrakeAction, ETriggerEvent::Started, [this](const FInputActionValue&) { SetHandbrake(true); });
		Input->BindActionValueLambda(HandbrakeAction, ETriggerEvent::Completed, [this](const FInputActionValue&) { SetHandbrake(false); });
	}
	if (HornAction)
	{
		Input->BindAction(HornAction, ETriggerEvent::Started, this, &ADabdabaVehiclePawn::PressHorn);
	}
	if (ShiftUpAction)
	{
		Input->BindAction(ShiftUpAction, ETriggerEvent::Started, this, &ADabdabaVehiclePawn::ShiftUp);
	}
	if (ShiftDownAction)
	{
		Input->BindAction(ShiftDownAction, ETriggerEvent::Started, this, &ADabdabaVehiclePawn::ShiftDown);
	}
	if (ExitAction)
	{
		Input->BindAction(ExitAction, ETriggerEvent::Started, this, &ADabdabaVehiclePawn::RequestExit);
	}
}

void ADabdabaVehiclePawn::SetHandbrake(bool bOn)
{
	if (UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement())
	{
		Movement->SetHandbrakeInput(bOn);
	}
}

void ADabdabaVehiclePawn::ShiftUp()
{
	UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	if (Movement && !bAutomaticGears)
	{
		Movement->SetTargetGear(FMath::Min(Movement->GetCurrentGear() + 1, static_cast<int32>(Setup.Gears.ForwardRatios.size())), false);
	}
}

void ADabdabaVehiclePawn::ShiftDown()
{
	UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	if (Movement && !bAutomaticGears)
	{
		Movement->SetTargetGear(FMath::Max(Movement->GetCurrentGear() - 1, -1), false);
	}
}

void ADabdabaVehiclePawn::RequestExit()
{
	APlayerController* PC = GetDriverController();
	if (UDabdabaVehicleInteractionComponent* Interaction = PC ? PC->FindComponentByClass<UDabdabaVehicleInteractionComponent>() : nullptr)
	{
		Interaction->ServerExitVehicle();
	}
}

void ADabdabaVehiclePawn::ServerSetAutomaticGears_Implementation(bool bAutomatic)
{
	bAutomaticGears = bAutomatic || Setup.Gearbox != dabdaba::rules::EGearboxKind::Manual;
	OnRep_AutomaticGears();
}

void ADabdabaVehiclePawn::OnRep_AutomaticGears()
{
	if (UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement())
	{
		Movement->SetUseAutomaticGears(bAutomaticGears);
	}
}

void ADabdabaVehiclePawn::ServerSetIndicator_Implementation(EDabdabaIndicator NewIndicator)
{
	Indicator = NewIndicator <= EDabdabaIndicator::Hazard ? NewIndicator : EDabdabaIndicator::Off;
}

void ADabdabaVehiclePawn::ServerSetLPlate_Implementation(bool bFitted)
{
	bLPlate = bFitted;
}

void ADabdabaVehiclePawn::PressHorn()
{
	ServerHorn();
}

void ADabdabaVehiclePawn::ServerHorn_Implementation()
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastHornSeconds >= 0.4 && Damage->GetBreakdown() != EDabdabaBreakdown::BatteryDead)
	{
		LastHornSeconds = Now;
		MulticastHorn();
	}
}

void ADabdabaVehiclePawn::MulticastHorn_Implementation()
{
	OnHorn.Broadcast(this);
	if (UDabdabaTrafficSubsystem* Traffic = GetWorld()->GetSubsystem<UDabdabaTrafficSubsystem>())
	{
		Traffic->NotifyHorn(GetActorLocation(), GetActorForwardVector());
	}
	if (UDabdabaCrowdSubsystem* Crowd = GetWorld()->GetSubsystem<UDabdabaCrowdSubsystem>())
	{
		Crowd->NotifyDanger(GetActorLocation() + GetActorForwardVector() * 500.0, 600.f, 1.5f);
	}
}

// ------------------------------------------------------------------------------------------------- context button

FText ADabdabaVehiclePawn::GetInteractionLabel(APawn* User) const
{
	if (!CanInteract(User))
	{
		return FText::GetEmpty();
	}
	if (TwoWheeler->IsFallen() || bTippedOver)
	{
		return LOCTEXT("Lift", "Lift");
	}
	if (IsValid(GetDriver()))
	{
		return LOCTEXT("GetIn", "Get in");
	}
	return Setup.Class == EDabdabaVehicleClass::TwoWheeler ? LOCTEXT("Ride", "Ride") : LOCTEXT("Drive", "Drive");
}

bool ADabdabaVehiclePawn::CanInteract(APawn* User) const
{
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(User);
	return Character && !Character->IsDowned() && !Character->GetCurrentVehicle() && GetSpeedKmh() <= MaxEnterSpeedKmh && FindFreeSeat(true) != INDEX_NONE;
}

void ADabdabaVehiclePawn::Interact(APawn* User)
{
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(User);
	const AController* UserController = Character ? Character->GetController() : nullptr;
	if (UDabdabaVehicleInteractionComponent* Interaction = UserController ? UserController->FindComponentByClass<UDabdabaVehicleInteractionComponent>() : nullptr)
	{
		if (TwoWheeler->IsFallen() || bTippedOver)
		{
			Interaction->ServerSetUpright(this);
		}
		else
		{
			Interaction->ServerEnterVehicle(this, FindFreeSeat(true));
		}
	}
}

// ------------------------------------------------------------------------------------------------- debug

#if DABDABA_WITH_DEBUG_COMMANDS
namespace
{
	ADabdabaVehiclePawn* NearestVehicle(UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn)
		{
			return nullptr;
		}
		ADabdabaVehiclePawn* Best = nullptr;
		double BestDistance = FMath::Square(2000.0);
		for (TActorIterator<ADabdabaVehiclePawn> It(World); It; ++It)
		{
			const double Distance = FVector::DistSquared(It->GetActorLocation(), Pawn->GetActorLocation());
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Best = *It;
			}
		}
		return Best;
	}

	FAutoConsoleCommandWithWorldAndArgs GSpawnVehicleCommand(
		TEXT("Dabdaba.Vehicles.Spawn"),
		TEXT("Server: Dabdaba.Vehicles.Spawn <row>: spawns a vehicle 5 m in front of the first player."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
			if (!Pawn || Args.Num() < 1)
			{
				UE_LOG(LogDabdabaVehicles, Warning, TEXT("Needs a row id and a player"));
				return;
			}
			const FTransform Transform(FRotator(0.0, Pawn->GetActorRotation().Yaw, 0.0), Pawn->GetActorLocation() + Pawn->GetActorForwardVector() * 500.0);
			const ADabdabaVehiclePawn* Vehicle = ADabdabaVehiclePawn::SpawnVehicle(World, FName(*Args[0]), FString(), Transform);
			UE_LOG(LogDabdabaVehicles, Display, TEXT("Spawned %s"), *GetNameSafe(Vehicle));
		}));

	FAutoConsoleCommandWithWorldAndArgs GVehicleStateCommand(
		TEXT("Dabdaba.Vehicles.Set"),
		TEXT("Server, nearest vehicle: Dabdaba.Vehicles.Set fuel <units> | crash <km/h> | break <0-6> | repair <kind> | show"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ADabdabaVehiclePawn* Vehicle = NearestVehicle(World);
			if (!Vehicle || !Vehicle->HasAuthority() || Args.Num() < 1)
			{
				UE_LOG(LogDabdabaVehicles, Warning, TEXT("No vehicle within 20 m on this server"));
				return;
			}
			const FString Value = Args.Num() > 1 ? Args[1] : FString();
			if (Args[0] == TEXT("fuel"))
			{
				Vehicle->GetFuel()->SetUnits(FCString::Atof(*Value));
			}
			else if (Args[0] == TEXT("crash"))
			{
				FDabdabaCrashInfo Crash;
				Crash.DeltaVKmh = Crash.SpeedKmh = FCString::Atof(*Value);
				Crash.Location = Vehicle->GetActorLocation();
				Vehicle->HandleCrash(Crash);
			}
			else if (Args[0] == TEXT("break"))
			{
				Vehicle->GetDamage()->SetBreakdown(static_cast<EDabdabaBreakdown>(FMath::Clamp(FCString::Atoi(*Value), 0, 6)));
			}
			else if (Args[0] == TEXT("repair"))
			{
				Vehicle->ApplyRepair(FName(*Value));
			}
			const FDabdabaVehicleCondition& Condition = Vehicle->GetDamage()->GetCondition();
			UE_LOG(LogDabdabaVehicles, Display, TEXT("%s: %.0f km/h gear %d, fuel %.1f, engine %.2f, %d C, breakdown %d, seats %d/%d"), *Vehicle->GetVehicleRowId().ToString(), Vehicle->GetSpeedKmh(),
				Vehicle->GetGear(), Vehicle->GetFuelLitres(), Condition.Engine, Condition.EngineTemperatureC, static_cast<int32>(Condition.Breakdown), Vehicle->GetOccupantCount(), Vehicle->GetRatedSeats());
		}));
}
#endif

#undef LOCTEXT_NAMESPACE
