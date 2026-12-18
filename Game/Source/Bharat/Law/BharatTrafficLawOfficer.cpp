// Copyright [Working title]. All rights reserved.

#include "Law/BharatTrafficLawOfficer.h"

#include "Character/BharatCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatLawSubsystem.h"
#include "Law/BharatTrafficLawSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "Phone/BharatPhoneTypes.h"
#include "Vehicles/BharatVehiclePawn.h"

#define LOCTEXT_NAMESPACE "BharatTrafficOfficer"

namespace
{
	constexpr double WaveRangeCm = 2500.0;
	constexpr double PapersRangeCm = 1200.0;
	/** Time a driver has to pull over. */
	constexpr double StopSeconds = 20.0;
}

ABharatTrafficLawOfficer::ABharatTrafficLawOfficer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.5f;
	bReplicates = true;
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(34.f, 88.f);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	RootComponent = Capsule;
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Capsule);
	Mesh->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -88.0), FRotator(0.0, -90.0, 0.0));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ABharatTrafficLawOfficer::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatTrafficLawOfficer, Pose);
}

void ABharatTrafficLawOfficer::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(HasAuthority());
	UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	if (HasAuthority() && Law)
	{
		Law->RegisterNpcPolice(this);
	}
}

void ABharatTrafficLawOfficer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	if (HasAuthority() && Law)
	{
		Law->UnregisterNpcPolice(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ABharatTrafficLawOfficer::SetPose(EBharatTrafficOfficerPose NewPose)
{
	if (Pose != NewPose)
	{
		Pose = NewPose;
		ForceNetUpdate();
	}
}

void ABharatTrafficLawOfficer::FlagDown(ABharatVehiclePawn* Vehicle)
{
	if (!HasAuthority() || Stopped.IsValid() || !IsValid(Vehicle) || !Vehicle->GetDriver() || FVector::DistSquared(Vehicle->GetActorLocation(), GetActorLocation()) > FMath::Square(WaveRangeCm * 1.6))
	{
		return;
	}
	Stopped = Vehicle;
	StopDeadline = GetWorld()->GetTimeSeconds() + StopSeconds;
	Considered.Add(Vehicle, GetWorld()->GetTimeSeconds() + 600.0);
	SetPose(EBharatTrafficOfficerPose::StopSign);
	BharatGameplay::Notify(Vehicle->GetDriver(), BharatPhoneApps::Kaagaz, LOCTEXT("Stop", "Traffic police"), LOCTEXT("PullOver", "Pull over next to the officer and stop for a check."));
}

void ABharatTrafficLawOfficer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = GetWorld()->GetTimeSeconds();
	ABharatVehiclePawn* Vehicle = Stopped.Get();
	if (Vehicle)
	{
		SetActorRotation(FRotator(0.0, (Vehicle->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.0));
		const double Distance = FVector::Dist(Vehicle->GetActorLocation(), GetActorLocation());
		ABharatCharacter* Driver = Vehicle->GetDriver();
		if (!Driver)
		{
			Stopped.Reset();
		}
		else if (Vehicle->GetSpeedKmh() < 3.f && Distance <= PapersRangeCm)
		{
			if (UBharatTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UBharatTrafficLawSubsystem>())
			{
				TrafficLaw->CheckDocuments(this, Vehicle);
			}
			SetPose(EBharatTrafficOfficerPose::CheckingPapers);
			PoseUntil = Now + 6.0;
			Stopped.Reset();
		}
		else if (Now > StopDeadline || Distance > WaveRangeCm * 2.0)
		{
			// Waved down in plain sight and drove on.
			if (UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>())
			{
				Law->ReportCrime(Driver, TEXT("traffic_offence"), Vehicle->GetActorLocation(), nullptr);
			}
			Stopped.Reset();
		}
		return;
	}
	if (Now < PoseUntil)
	{
		return;
	}
	SetPose(EBharatTrafficOfficerPose::Directing);
	for (auto It = Considered.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid() || Now > It->Value)
		{
			It.RemoveCurrent();
		}
	}
	for (TActorIterator<ABharatVehiclePawn> It(GetWorld()); It; ++It)
	{
		if (BharatGameplay::IsPlayerPawn(It->GetDriver()) && !Considered.Contains(*It) && FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) < FMath::Square(WaveRangeCm))
		{
			Considered.Add(*It, Now + 300.0);
			if (FMath::FRand() < RandomCheckChance)
			{
				FlagDown(*It);
				return;
			}
		}
	}
}

#undef LOCTEXT_NAMESPACE
