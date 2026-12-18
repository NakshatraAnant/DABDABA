// Copyright [Working title]. All rights reserved.

#include "Combat/BharatLagCompensationComponent.h"

#include "Character/BharatCharacter.h"
#include "Combat/BharatBallisticsSubsystem.h"
#include "Combat/BharatCombatTypes.h"
#include "Components/CapsuleComponent.h"
#include "Core/BharatComponentInjection.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

BHARAT_INJECT_COMPONENT(ABharatCharacter, UBharatLagCompensationComponent, EBharatInjectWhere::Server);

UBharatLagCompensationComponent::UBharatLagCompensationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Record after movement so the sample matches what clients were sent this frame.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(false);
}

void UBharatLagCompensationComponent::BeginPlay()
{
	Super::BeginPlay();
	const bool bServer = GetOwner() && GetOwner()->HasAuthority();
	SetComponentTickEnabled(bServer);
	if (UBharatBallisticsSubsystem* Ballistics = bServer ? GetWorld()->GetSubsystem<UBharatBallisticsSubsystem>() : nullptr)
	{
		Ballistics->RegisterTarget(this);
	}
}

void UBharatLagCompensationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBharatBallisticsSubsystem* Ballistics = GetWorld() ? GetWorld()->GetSubsystem<UBharatBallisticsSubsystem>() : nullptr)
	{
		Ballistics->UnregisterTarget(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UBharatLagCompensationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (const AActor* Owner = GetOwner())
	{
		RecordSample(GetWorld()->GetTimeSeconds(), Owner->GetActorLocation(), static_cast<float>(Owner->GetActorRotation().Yaw));
	}
}

void UBharatLagCompensationComponent::RecordSample(double TimeS, const FVector& Location, float YawDeg)
{
	History.Record(TimeS, BharatCombat::ToVec(Location), YawDeg);
}

bool UBharatLagCompensationComponent::GetRewoundCapsuleCenter(double ServerTimeS, FVector& OutCenter, float& OutYawDeg) const
{
	bharat::rules::FTimedPosition Sample;
	if (!History.Sample(ServerTimeS, Sample))
	{
		return false;
	}
	OutCenter = BharatCombat::FromVec(Sample.Position);
	OutYawDeg = static_cast<float>(Sample.YawDeg);
	return true;
}

float UBharatLagCompensationComponent::GetCapsuleHalfHeight() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character && Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
}

float UBharatLagCompensationComponent::GetCapsuleRadius() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character && Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleRadius() : 34.f;
}
