// Copyright [Working title]. All rights reserved.

#include "Law/BharatHeistStageTrigger.h"

#include "Character/BharatCharacter.h"
#include "Components/BoxComponent.h"
#include "Core/BharatCollision.h"
#include "Engine/World.h"
#include "Law/BharatHeistSubsystem.h"

ABharatHeistStageTrigger::ABharatHeistStageTrigger()
{
	PrimaryActorTick.bCanEverTick = false;
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(300.f, 300.f, 200.f));
	Box->SetCollisionProfileName(BharatCollision::ZoneVolumeProfile);
	RootComponent = Box;
}

void ABharatHeistStageTrigger::BeginPlay()
{
	Super::BeginPlay();
	if (UBharatHeistSubsystem* Heists = GetWorld()->GetSubsystem<UBharatHeistSubsystem>())
	{
		Heists->RegisterTrigger(this);
	}
}

void ABharatHeistStageTrigger::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBharatHeistSubsystem* Heists = GetWorld() ? GetWorld()->GetSubsystem<UBharatHeistSubsystem>() : nullptr)
	{
		Heists->UnregisterTrigger(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ABharatHeistStageTrigger::Contains(const ABharatCharacter* Character) const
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
