// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaTrafficLawOfficer.h"

#include "Character/DabdabaCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Law/DabdabaTrafficLawSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "Phone/DabdabaPhoneTypes.h"
#include "Vehicles/DabdabaVehiclePawn.h"

#define LOCTEXT_NAMESPACE "DabdabaTrafficOfficer"

namespace
{
	constexpr double WaveRangeCm = 2500.0;
	constexpr double PapersRangeCm = 1200.0;
	/** Time a driver has to pull over. */
	constexpr double StopSeconds = 20.0;
}

ADabdabaTrafficLawOfficer::ADabdabaTrafficLawOfficer()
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

void ADabdabaTrafficLawOfficer::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADabdabaTrafficLawOfficer, Pose);
}

void ADabdabaTrafficLawOfficer::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(HasAuthority());
	UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	if (HasAuthority() && Law)
	{
		Law->RegisterNpcPolice(this);
	}
}

void ADabdabaTrafficLawOfficer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	if (HasAuthority() && Law)
	{
		Law->UnregisterNpcPolice(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ADabdabaTrafficLawOfficer::SetPose(EDabdabaTrafficOfficerPose NewPose)
{
	if (Pose != NewPose)
	{
		Pose = NewPose;
		ForceNetUpdate();
	}
}

void ADabdabaTrafficLawOfficer::FlagDown(ADabdabaVehiclePawn* Vehicle)
{
	if (!HasAuthority() || Stopped.IsValid() || !IsValid(Vehicle) || !Vehicle->GetDriver() || FVector::DistSquared(Vehicle->GetActorLocation(), GetActorLocation()) > FMath::Square(WaveRangeCm * 1.6))
	{
		return;
	}
	Stopped = Vehicle;
	StopDeadline = GetWorld()->GetTimeSeconds() + StopSeconds;
	Considered.Add(Vehicle, GetWorld()->GetTimeSeconds() + 600.0);
	SetPose(EDabdabaTrafficOfficerPose::StopSign);
	DabdabaGameplay::Notify(Vehicle->GetDriver(), DabdabaPhoneApps::Kaagaz, LOCTEXT("Stop", "Traffic police"), LOCTEXT("PullOver", "Pull over next to the officer and stop for a check."));
}

void ADabdabaTrafficLawOfficer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = GetWorld()->GetTimeSeconds();
	ADabdabaVehiclePawn* Vehicle = Stopped.Get();
	if (Vehicle)
	{
		SetActorRotation(FRotator(0.0, (Vehicle->GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.0));
		const double Distance = FVector::Dist(Vehicle->GetActorLocation(), GetActorLocation());
		ADabdabaCharacter* Driver = Vehicle->GetDriver();
		if (!Driver)
		{
			Stopped.Reset();
		}
		else if (Vehicle->GetSpeedKmh() < 3.f && Distance <= PapersRangeCm)
		{
			if (UDabdabaTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UDabdabaTrafficLawSubsystem>())
			{
				TrafficLaw->CheckDocuments(this, Vehicle);
			}
			SetPose(EDabdabaTrafficOfficerPose::CheckingPapers);
			PoseUntil = Now + 6.0;
			Stopped.Reset();
		}
		else if (Now > StopDeadline || Distance > WaveRangeCm * 2.0)
		{
			// Waved down in plain sight and drove on.
			if (UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>())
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
	SetPose(EDabdabaTrafficOfficerPose::Directing);
	for (auto It = Considered.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid() || Now > It->Value)
		{
			It.RemoveCurrent();
		}
	}
	for (TActorIterator<ADabdabaVehiclePawn> It(GetWorld()); It; ++It)
	{
		if (DabdabaGameplay::IsPlayerPawn(It->GetDriver()) && !Considered.Contains(*It) && FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) < FMath::Square(WaveRangeCm))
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
