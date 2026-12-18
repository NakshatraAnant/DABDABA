// Copyright [Working title]. All rights reserved.

#include "World/BharatTrafficSignalActor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

ABharatTrafficSignalActor::ABharatTrafficSignalActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
}

void ABharatTrafficSignalActor::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(GetNetMode() != NM_DedicatedServer);
}

void ABharatTrafficSignalActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UBharatRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UBharatRoadGraphSubsystem>();
	if (!Roads)
	{
		return;
	}
	const FBharatRoadTile& Tile = Roads->GetTile(Roads->TileAt(GetActorLocation()));
	const FBharatRoadSignal* Signal = nullptr;
	double Best = TNumericLimits<double>::Max();
	for (const FBharatRoadSignal& Candidate : Tile.Signals)
	{
		const double Distance = FVector::DistSquared2D(Candidate.Position, GetActorLocation());
		if (SignalId.IsEmpty() ? Distance < Best : Candidate.Id == SignalId)
		{
			Best = Distance;
			Signal = &Candidate;
		}
	}
	if (!Signal)
	{
		return;
	}
	const bharat::rules::FSignalState State = Roads->GetSignalState(*Signal, Group, Roads->GetServerSecondsPrecise());
	const EBharatSignalLight NewLight = UBharatRoadGraphSubsystem::ToLight(State.Light);
	Countdown = FMath::CeilToInt(static_cast<float>(State.SecondsRemaining));
	if (bShown && NewLight == Light && bWalk == State.bPedestrianWalk)
	{
		return;
	}
	bShown = true;
	Light = NewLight;
	bWalk = State.bPedestrianWalk;
	Mesh->SetScalarParameterValueOnMaterials(TEXT("Red"), Light == EBharatSignalLight::Red ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("Amber"), Light == EBharatSignalLight::Amber ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("Green"), Light == EBharatSignalLight::Green ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("Walk"), bWalk ? 1.f : 0.f);
}
