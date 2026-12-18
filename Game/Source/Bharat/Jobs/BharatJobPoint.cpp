// Copyright [Working title]. All rights reserved.

#include "Jobs/BharatJobPoint.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Jobs/BharatJobSubsystem.h"

ABharatJobPoint::ABharatJobPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ABharatJobPoint::BeginPlay()
{
	Super::BeginPlay();
	if (UBharatJobSubsystem* Jobs = GetWorld()->GetSubsystem<UBharatJobSubsystem>())
	{
		Jobs->RegisterPoint(this);
	}
}

void ABharatJobPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBharatJobSubsystem* Jobs = GetWorld() ? GetWorld()->GetSubsystem<UBharatJobSubsystem>() : nullptr)
	{
		Jobs->UnregisterPoint(this);
	}
	Super::EndPlay(EndPlayReason);
}
