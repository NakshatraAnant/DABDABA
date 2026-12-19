// Copyright DABDABA. All rights reserved.

#include "Combat/DabdabaLagCompensationComponent.h"

#include "Character/DabdabaCharacter.h"
#include "Combat/DabdabaBallisticsSubsystem.h"
#include "Combat/DabdabaCombatTypes.h"
#include "Components/CapsuleComponent.h"
#include "Core/DabdabaComponentInjection.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

DABDABA_INJECT_COMPONENT(ADabdabaCharacter, UDabdabaLagCompensationComponent, EDabdabaInjectWhere::Server);

UDabdabaLagCompensationComponent::UDabdabaLagCompensationComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Record after movement so the sample matches what clients were sent this frame.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(false);
}

void UDabdabaLagCompensationComponent::BeginPlay()
{
	Super::BeginPlay();
	const bool bServer = GetOwner() && GetOwner()->HasAuthority();
	SetComponentTickEnabled(bServer);
	if (UDabdabaBallisticsSubsystem* Ballistics = bServer ? GetWorld()->GetSubsystem<UDabdabaBallisticsSubsystem>() : nullptr)
	{
		Ballistics->RegisterTarget(this);
	}
}

void UDabdabaLagCompensationComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaBallisticsSubsystem* Ballistics = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaBallisticsSubsystem>() : nullptr)
	{
		Ballistics->UnregisterTarget(this);
	}
	Super::EndPlay(EndPlayReason);
}

void UDabdabaLagCompensationComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (const AActor* Owner = GetOwner())
	{
		RecordSample(GetWorld()->GetTimeSeconds(), Owner->GetActorLocation(), static_cast<float>(Owner->GetActorRotation().Yaw));
	}
}

void UDabdabaLagCompensationComponent::RecordSample(double TimeS, const FVector& Location, float YawDeg)
{
	History.Record(TimeS, DabdabaCombat::ToVec(Location), YawDeg);
}

bool UDabdabaLagCompensationComponent::GetRewoundCapsuleCenter(double ServerTimeS, FVector& OutCenter, float& OutYawDeg) const
{
	dabdaba::rules::FTimedPosition Sample;
	if (!History.Sample(ServerTimeS, Sample))
	{
		return false;
	}
	OutCenter = DabdabaCombat::FromVec(Sample.Position);
	OutYawDeg = static_cast<float>(Sample.YawDeg);
	return true;
}

float UDabdabaLagCompensationComponent::GetCapsuleHalfHeight() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character && Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
}

float UDabdabaLagCompensationComponent::GetCapsuleRadius() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character && Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleRadius() : 34.f;
}
