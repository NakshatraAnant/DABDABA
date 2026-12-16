// Copyright [Working title]. All rights reserved.

#include "History/BharatHistoryGameState.h"

#include "Engine/LevelStreamingDynamic.h"
#include "EngineUtils.h"
#include "History/BharatHistoryMissionDefinition.h"
#include "History/BharatHistorySubsystem.h"
#include "Net/UnrealNetwork.h"

namespace
{
	void ShowTaggedActors(UWorld* World, FName Tag, bool bShow)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(Tag))
			{
				It->SetActorHiddenInGame(!bShow);
				It->SetActorEnableCollision(bShow);
			}
		}
	}
}

void ABharatHistoryGameState::BeginPlay()
{
	Super::BeginPlay();
	// A player who joins during the ending already has the phase and must not see the period site again.
	if (!bShowingToday)
	{
		ShowTaggedActors(GetWorld(), BharatHistoryTags::Today, false);
	}
}

void ABharatHistoryGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatHistoryGameState, MissionId);
	DOREPLIFETIME(ABharatHistoryGameState, Phase);
	DOREPLIFETIME(ABharatHistoryGameState, Objectives);
	DOREPLIFETIME(ABharatHistoryGameState, CheckpointId);
	DOREPLIFETIME(ABharatHistoryGameState, CheckpointCount);
}

void ABharatHistoryGameState::SetMissionId(FName InMissionId)
{
	MissionId = InMissionId;
	OnRep_Phase();
}

void ABharatHistoryGameState::SetPhase(EBharatHistoryPhase InPhase)
{
	Phase = InPhase;
	OnRep_Phase();
}

void ABharatHistoryGameState::SetObjectives(const TArray<FBharatHistoryObjectiveStatus>& InObjectives)
{
	Objectives = InObjectives;
	OnRep_State();
}

void ABharatHistoryGameState::SetCheckpoint(FName InCheckpointId, int32 InCheckpointCount)
{
	CheckpointId = InCheckpointId;
	CheckpointCount = InCheckpointCount;
	OnRep_State();
}

void ABharatHistoryGameState::OnRep_Phase()
{
	if (Phase >= EBharatHistoryPhase::Ending)
	{
		ShowSiteToday();
	}
	OnHistoryStateChanged.Broadcast();
}

void ABharatHistoryGameState::OnRep_State()
{
	OnHistoryStateChanged.Broadcast();
}

void ABharatHistoryGameState::ShowSiteToday()
{
	const UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this);
	const UBharatHistoryMissionDefinition* Mission = History ? History->GetMission(MissionId) : nullptr;
	// The mission id and the phase can arrive in separate updates; each one calls this again.
	if (bShowingToday || !Mission)
	{
		return;
	}
	bShowingToday = true;
	ShowTaggedActors(GetWorld(), BharatHistoryTags::Period, false);
	ShowTaggedActors(GetWorld(), BharatHistoryTags::Today, true);
	if (!Mission->EndingLevel.IsNull())
	{
		bool bSuccess = false;
		// The same name on the server and every client, so actors in the level resolve over the network.
		ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(this, Mission->EndingLevel, FVector::ZeroVector, FRotator::ZeroRotator, bSuccess, TEXT("HistorySiteToday"));
		if (!bSuccess)
		{
			UE_LOG(LogBharatHistory, Error, TEXT("Could not load the present-day level of %s"), *MissionId.ToString());
		}
	}
}
