// Copyright DABDABA. All rights reserved.

#include "World/DabdabaTrafficSignalActor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

ADabdabaTrafficSignalActor::ADabdabaTrafficSignalActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
}

void ADabdabaTrafficSignalActor::BeginPlay()
{
	Super::BeginPlay();
	SetActorTickEnabled(GetNetMode() != NM_DedicatedServer);
}

void ADabdabaTrafficSignalActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UDabdabaRoadGraphSubsystem* Roads = GetWorld()->GetSubsystem<UDabdabaRoadGraphSubsystem>();
	if (!Roads)
	{
		return;
	}
	const FDabdabaRoadTile& Tile = Roads->GetTile(Roads->TileAt(GetActorLocation()));
	const FDabdabaRoadSignal* Signal = nullptr;
	double Best = TNumericLimits<double>::Max();
	for (const FDabdabaRoadSignal& Candidate : Tile.Signals)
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
	const dabdaba::rules::FSignalState State = Roads->GetSignalState(*Signal, Group, Roads->GetServerSecondsPrecise());
	const EDabdabaSignalLight NewLight = UDabdabaRoadGraphSubsystem::ToLight(State.Light);
	Countdown = FMath::CeilToInt(static_cast<float>(State.SecondsRemaining));
	if (bShown && NewLight == Light && bWalk == State.bPedestrianWalk)
	{
		return;
	}
	bShown = true;
	Light = NewLight;
	bWalk = State.bPedestrianWalk;
	Mesh->SetScalarParameterValueOnMaterials(TEXT("Red"), Light == EDabdabaSignalLight::Red ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("Amber"), Light == EDabdabaSignalLight::Amber ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("Green"), Light == EDabdabaSignalLight::Green ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("Walk"), bWalk ? 1.f : 0.f);
}
