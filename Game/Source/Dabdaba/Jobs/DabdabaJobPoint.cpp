// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaJobPoint.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Jobs/DabdabaJobSubsystem.h"

ADabdabaJobPoint::ADabdabaJobPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADabdabaJobPoint::BeginPlay()
{
	Super::BeginPlay();
	if (UDabdabaJobSubsystem* Jobs = GetWorld()->GetSubsystem<UDabdabaJobSubsystem>())
	{
		Jobs->RegisterPoint(this);
	}
}

void ADabdabaJobPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaJobSubsystem* Jobs = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaJobSubsystem>() : nullptr)
	{
		Jobs->UnregisterPoint(this);
	}
	Super::EndPlay(EndPlayReason);
}
