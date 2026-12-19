// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistoryGameState.h"

#include "Engine/LevelStreamingDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "History/DabdabaHistoryMissionDefinition.h"
#include "History/DabdabaHistorySubsystem.h"
#include "Look/DabdabaLookSubsystem.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr float TimeFadeSeconds = 2.5f;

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
		ShowRightTime();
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
	ShowRightTime();
	OnHistoryStateChanged.Broadcast();
}

void ADabdabaHistoryGameState::OnRep_State()
{
	ShowRightTime();
	OnHistoryStateChanged.Broadcast();
}

const UDabdabaHistoryMissionDefinition* ADabdabaHistoryGameState::GetMission() const
{
	const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	return History ? History->GetMission(MissionId) : nullptr;
}

bool ADabdabaHistoryGameState::IsAnyActive(const TArray<FName>& Ids) const
{
	return Objectives.ContainsByPredicate([&Ids](const FDabdabaHistoryObjectiveStatus& Each)
	{
		return Each.State == EDabdabaHistoryObjectiveState::Active && Ids.Contains(Each.Id);
	});
}

bool ADabdabaHistoryGameState::IsPresentDay() const
{
	const UDabdabaHistoryMissionDefinition* Mission = GetMission();
	return Phase >= EDabdabaHistoryPhase::Ending || (Mission && IsAnyActive(Mission->PresentObjectives));
}

bool ADabdabaHistoryGameState::IsUnarmed() const
{
	const UDabdabaHistoryMissionDefinition* Mission = GetMission();
	return IsPresentDay() || (Mission && IsAnyActive(Mission->UnarmedObjectives));
}

void ADabdabaHistoryGameState::ShowRightTime()
{
	// The mission id, the phase and the objectives can arrive in separate updates; each one calls this again.
	const bool bToday = IsPresentDay();
	if (GetMission() && GetWorld() && !bLookShown)
	{
		ShowLook(bToday);
	}
	if (!GetMission() || bToday == bShowingToday || !GetWorld())
	{
		return;
	}
	ShowSite(bToday);
	const APlayerController* Local = GetWorld()->GetFirstPlayerController();
	if (Local && Local->IsLocalController() && Local->PlayerCameraManager)
	{
		// The page fills with light, and the other time is there.
		Local->PlayerCameraManager->StartCameraFade(1.f, 0.f, TimeFadeSeconds, FLinearColor(0.93f, 0.86f, 0.72f), true);
	}
}

void ADabdabaHistoryGameState::ShowLook(bool bToday)
{
	if (UDabdabaLookSubsystem* Look = UDabdabaLookSubsystem::Get(this))
	{
		bLookShown = true;
		Look->SetHistoryScene(MissionId, bToday);
	}
}

void ADabdabaHistoryGameState::ShowSite(bool bToday)
{
	ShowLook(bToday);
	const UDabdabaHistoryMissionDefinition* Mission = GetMission();
	bShowingToday = bToday;
	ShowTaggedActors(GetWorld(), DabdabaHistoryTags::Period, !bToday);
	ShowTaggedActors(GetWorld(), DabdabaHistoryTags::Today, bToday);
	if (TodayLevel)
	{
		TodayLevel->SetShouldBeVisible(bToday);
	}
	else if (bToday && !Mission->EndingLevel.IsNull())
	{
		bool bSuccess = false;
		// The same name on the server and every client, so actors in the level resolve over the network.
		TodayLevel = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(this, Mission->EndingLevel, FVector::ZeroVector, FRotator::ZeroRotator, bSuccess, TEXT("HistorySiteToday"));
		if (!bSuccess)
		{
			UE_LOG(LogDabdabaHistory, Error, TEXT("Could not load the present-day level of %s"), *MissionId.ToString());
		}
	}
}
