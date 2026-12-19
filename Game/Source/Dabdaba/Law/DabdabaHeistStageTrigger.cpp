// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaHeistStageTrigger.h"

#include "Character/DabdabaCharacter.h"
#include "Components/BoxComponent.h"
#include "Core/DabdabaCollision.h"
#include "Engine/World.h"
#include "Law/DabdabaHeistSubsystem.h"

ADabdabaHeistStageTrigger::ADabdabaHeistStageTrigger()
{
	PrimaryActorTick.bCanEverTick = false;
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(300.f, 300.f, 200.f));
	Box->SetCollisionProfileName(DabdabaCollision::ZoneVolumeProfile);
	RootComponent = Box;
}

void ADabdabaHeistStageTrigger::BeginPlay()
{
	Super::BeginPlay();
	if (UDabdabaHeistSubsystem* Heists = GetWorld()->GetSubsystem<UDabdabaHeistSubsystem>())
	{
		Heists->RegisterTrigger(this);
	}
}

void ADabdabaHeistStageTrigger::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaHeistSubsystem* Heists = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaHeistSubsystem>() : nullptr)
	{
		Heists->UnregisterTrigger(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ADabdabaHeistStageTrigger::Contains(const ADabdabaCharacter* Character) const
{
	if (!Character)
	{
		return false;
	}
	// Tested by position, so a crew arriving in a car counts as well as one on foot.
	const FVector Local = Box->GetComponentTransform().InverseTransformPosition(Character->GetActorLocation());
	const FVector Extent = Box->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}
