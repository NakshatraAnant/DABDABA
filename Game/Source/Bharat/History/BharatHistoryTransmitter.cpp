// Copyright [Working title]. All rights reserved.

#include "History/BharatHistoryTransmitter.h"

#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

namespace HistRules = bharat::rules::history;

ABharatHistoryTransmitter::ABharatHistoryTransmitter()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Dial = static_cast<float>(State.DialM);
}

void ABharatHistoryTransmitter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatHistoryTransmitter, Dial);
	DOREPLIFETIME(ABharatHistoryTransmitter, SignalQuality);
	DOREPLIFETIME(ABharatHistoryTransmitter, bOnAir);
	DOREPLIFETIME(ABharatHistoryTransmitter, bPacked);
	DOREPLIFETIME(ABharatHistoryTransmitter, InstalledParts);
}

void ABharatHistoryTransmitter::Configure(const HistRules::FRadioConfig& InConfig, int32 Seed)
{
	Config = InConfig;
	State = HistRules::FRadioState();
	Drift.Initialize(Seed);
	SyncReplicated();
}

bool ABharatHistoryTransmitter::InstallPart(FName PartId)
{
	// Parts are numbered per install so several identical "item_radio_part" pickups count separately.
	const std::string Id = std::string(TCHAR_TO_UTF8(*PartId.ToString())) + "#" + std::to_string(State.InstalledParts.size());
	const bool bInstalled = !bPacked && HistRules::InstallPart(Config, State, Id);
	SyncReplicated();
	return bInstalled;
}

bool ABharatHistoryTransmitter::SetOnAir(bool bOn)
{
	const bool bChanged = !bPacked && HistRules::SetOnAir(Config, State, bOn);
	SyncReplicated();
	return bChanged;
}

int32 ABharatHistoryTransmitter::StepBroadcast(float DialInputMPerSecond, float DeltaSeconds)
{
	if (bPacked)
	{
		return 0;
	}
	// Drift noise in [-1, 1]: valves warm up and the frequency wanders; the operator keeps correcting.
	const double Noise = static_cast<double>(Drift.FRandRange(-1.f, 1.f));
	const int32 Segments = HistRules::StepBroadcast(Config, State, DialInputMPerSecond, Noise, DeltaSeconds);
	SyncReplicated();
	return Segments;
}

void ABharatHistoryTransmitter::Pack()
{
	HistRules::SetOnAir(Config, State, false);
	bPacked = true;
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SyncReplicated();
}

void ABharatHistoryTransmitter::Unpack(const FTransform& Where)
{
	SetActorTransform(Where);
	bPacked = false;
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	SyncReplicated();
}

ABharatHistoryTransmitter::FSaved ABharatHistoryTransmitter::Save() const
{
	FSaved Saved;
	Saved.State = State;
	Saved.Transform = GetActorTransform();
	Saved.bPacked = bPacked;
	return Saved;
}

void ABharatHistoryTransmitter::Restore(const FSaved& Saved)
{
	State = Saved.State;
	State.bOnAir = false;
	State.ContinuousOnAirSeconds = 0.0;
	State.SegmentProgressSeconds = 0.0;
	if (Saved.bPacked)
	{
		SetActorTransform(Saved.Transform);
		Pack();
	}
	else
	{
		Unpack(Saved.Transform);
	}
}

void ABharatHistoryTransmitter::SyncReplicated()
{
	Dial = static_cast<float>(State.DialM);
	SignalQuality = static_cast<float>(State.SignalQuality);
	bOnAir = State.bOnAir;
	InstalledParts = static_cast<int32>(State.InstalledParts.size());
}

ABharatHistoryTransmitter* ABharatHistoryTransmitter::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	TActorIterator<ABharatHistoryTransmitter> It(World);
	return It ? *It : nullptr;
}
