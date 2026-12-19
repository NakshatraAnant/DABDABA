// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistoryGameState.h"

#include "Engine/LevelStreamingDynamic.h"
#include "EngineUtils.h"
#include "History/DabdabaHistoryMissionDefinition.h"
#include "History/DabdabaHistorySubsystem.h"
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

void ADabdabaHistoryGameState::BeginPlay()
{
	Super::BeginPlay();
	// A player who joins during the ending already has the phase and must not see the period site again.
	if (!bShowingToday)
	{
		ShowTaggedActors(GetWorld(), DabdabaHistoryTags::Today, false);
	}
}

void ADabdabaHistoryGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADabdabaHistoryGameState, MissionId);
	DOREPLIFETIME(ADabdabaHistoryGameState, Phase);
	DOREPLIFETIME(ADabdabaHistoryGameState, Objectives);
	DOREPLIFETIME(ADabdabaHistoryGameState, CheckpointId);
	DOREPLIFETIME(ADabdabaHistoryGameState, CheckpointCount);
}

void ADabdabaHistoryGameState::SetMissionId(FName InMissionId)
{
	MissionId = InMissionId;
	OnRep_Phase();
}

void ADabdabaHistoryGameState::SetPhase(EDabdabaHistoryPhase InPhase)
{
	Phase = InPhase;
	OnRep_Phase();
}

void ADabdabaHistoryGameState::SetObjectives(const TArray<FDabdabaHistoryObjectiveStatus>& InObjectives)
{
	Objectives = InObjectives;
	OnRep_State();
}

void ADabdabaHistoryGameState::SetCheckpoint(FName InCheckpointId, int32 InCheckpointCount)
{
	CheckpointId = InCheckpointId;
	CheckpointCount = InCheckpointCount;
	OnRep_State();
}

void ADabdabaHistoryGameState::OnRep_Phase()
{
	if (Phase >= EDabdabaHistoryPhase::Ending)
	{
		ShowSiteToday();
	}
	OnHistoryStateChanged.Broadcast();
}

void ADabdabaHistoryGameState::OnRep_State()
{
	OnHistoryStateChanged.Broadcast();
}

void ADabdabaHistoryGameState::ShowSiteToday()
{
	const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	const UDabdabaHistoryMissionDefinition* Mission = History ? History->GetMission(MissionId) : nullptr;
	// The mission id and the phase can arrive in separate updates; each one calls this again.
	if (bShowingToday || !Mission)
	{
		return;
	}
	bShowingToday = true;
	ShowTaggedActors(GetWorld(), DabdabaHistoryTags::Period, false);
	ShowTaggedActors(GetWorld(), DabdabaHistoryTags::Today, true);
	if (!Mission->EndingLevel.IsNull())
	{
		bool bSuccess = false;
		// The same name on the server and every client, so actors in the level resolve over the network.
		ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(this, Mission->EndingLevel, FVector::ZeroVector, FRotator::ZeroRotator, bSuccess, TEXT("HistorySiteToday"));
		if (!bSuccess)
		{
			UE_LOG(LogDabdabaHistory, Error, TEXT("Could not load the present-day level of %s"), *MissionId.ToString());
		}
	}
}
