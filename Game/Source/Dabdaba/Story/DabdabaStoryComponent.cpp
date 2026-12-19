// Copyright DABDABA. All rights reserved.

#include "Story/DabdabaStoryComponent.h"

#include "Character/DabdabaAppearance.h"
#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaComponentInjection.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Story/DabdabaAncestorLibrary.h"
#include "Story/DabdabaStoryActors.h"
#include "Story/DabdabaStoryDirector.h"
#include "UI/DabdabaText.h"
#include "Vehicles/DabdabaVehiclePawn.h"

DABDABA_INJECT_COMPONENT(ADabdabaPlayerController, UDabdabaStoryComponent, EDabdabaInjectWhere::Server);

namespace StoryRules = dabdaba::rules::story;

namespace DabdabaStoryComponentPrivate
{
	constexpr double RetrySeconds = 10.0;
	/** Nakama's clock and ours start a step a moment apart. */
	constexpr double ClockRoomSeconds = 0.5;
	/** The longest a subtitle stays (DialogueRules), so a lost "done" message never stops the story. */
	constexpr double LongestLineSeconds = 10.0;
	constexpr double EventGapSeconds = 1.0;
	constexpr double RoomPollSeconds = 8.0;
	const FName RoomRented(TEXT("room_rented"));
	const FName PresentLullabyScene(TEXT("lullaby"));
	const FName PresentLullaby(TEXT("lullaby_present"));

	std::string ToStd(FName Name)
	{
		return std::string(TCHAR_TO_UTF8(*Name.ToString()));
	}

	FName ToName(const std::string& Text)
	{
		return Text.empty() ? FName() : FName(UTF8_TO_TCHAR(Text.c_str()));
	}
}

namespace StoryComponentPrivate = DabdabaStoryComponentPrivate;

UDabdabaStoryComponent::UDabdabaStoryComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 0.1f;
	SetIsReplicatedByDefault(true);
}

void UDabdabaStoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UDabdabaStoryComponent, View, COND_OwnerOnly);
}

void UDabdabaStoryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetOwner()->HasAuthority() && LentVehicle.IsValid())
	{
		LentVehicle->Destroy();
	}
	Super::EndPlay(EndPlayReason);
}

UDabdabaStoryComponent* UDabdabaStoryComponent::Get(const AActor* Player)
{
	if (!Player)
	{
		return nullptr;
	}
	if (UDabdabaStoryComponent* Own = Player->FindComponentByClass<UDabdabaStoryComponent>())
	{
		return Own;
	}
	const ADabdabaCharacter* Character = DabdabaGameplay::GetCharacterFrom(const_cast<AActor*>(Player));
	const AController* Controller = Character ? Character->GetOwningController() : nullptr;
	return Controller ? Controller->FindComponentByClass<UDabdabaStoryComponent>() : nullptr;
}

ADabdabaPlayerController* UDabdabaStoryComponent::GetController() const
{
	return Cast<ADabdabaPlayerController>(GetOwner());
}

ADabdabaCharacter* UDabdabaStoryComponent::GetBody() const
{
	const ADabdabaPlayerController* Controller = GetController();
	return Controller ? Controller->GetDabdabaCharacter() : nullptr;
}

UDabdabaStoryDirector* UDabdabaStoryComponent::GetDirector() const
{
	return UDabdabaStoryDirector::Get(this);
}

const FDabdabaStoryObjective* UDabdabaStoryComponent::GetObjective() const
{
	const UDabdabaStoryDirector* Director = GetDirector();
	const UDabdabaStoryMissionDefinition* Running = Director ? Director->GetMission(View.MissionId) : nullptr;
	return Running ? Running->FindObjective(View.ObjectiveId) : nullptr;
}

void UDabdabaStoryComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ADabdabaPlayerController* Controller = GetController();
	if (GetOwner()->HasAuthority())
	{
		TickServer(DeltaTime);
	}
	if (Controller && Controller->IsLocalController())
	{
		TickClient(DeltaTime);
	}
}

// ---- Server: loading and saving ------------------------------------------------------------------------------------

void UDabdabaStoryComponent::BeginStory(const FString& InCharacterId)
{
	CharacterId = InCharacterId;
	Mission = nullptr;
	ObjectiveId = NAME_None;
	bBusy = false;
	bDirty = false;
	Load();
}

void UDabdabaStoryComponent::Load()
{
	if (CharacterId.IsEmpty() || bBusy)
	{
		return;
	}
	bBusy = true;
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_campaign_load"), DabdabaGameplay::CharacterPayload(CharacterId), FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		HandleState(Result, false);
	}));
}

void UDabdabaStoryComponent::HandleState(const FDabdabaRpcResult& Result, bool bStarted)
{
	bBusy = false;
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Result.bOk || !Result.Payload.IsValid())
	{
		UE_LOG(LogDabdabaStory, Warning, TEXT("Story call for %s refused: %s"), *CharacterId, *Result.Reason);
		// Too early is only a matter of waiting. Anything else means our copy is wrong, so the saved one is read again.
		const bool bEarly = Result.Reason == TEXT("story_too_fast");
		NextSend = Now + (bEarly ? 2.0 : StoryComponentPrivate::RetrySeconds);
		if (!bEarly)
		{
			bDirty = false;
			Mission = nullptr;
			NextPoll = NextSend;
		}
		return;
	}
	ApplyState(FDabdabaStoryState::FromJson(*Result.Payload));
	if (bStarted)
	{
		ClientNotice(Mission ? Mission->TitleKey() : FString());
	}
}

void UDabdabaStoryComponent::ApplyState(const FDabdabaStoryState& State)
{
	// Only the load call says who the hero is; the others are refused for anyone else.
	const bool bFinishedOne = State.Done.Num() > Saved.Done.Num() && Saved.Done.Num() > 0;
	Saved = State;
	if (const ADabdabaCharacter* Body = GetBody())
	{
		if (ADabdabaPlayerState* PlayerState = Body->GetDabdabaPlayerState())
		{
			PlayerState->SetInPrologue(!Saved.bOnlineCity);
		}
	}
	if (bFinishedOne)
	{
		ClientNotice(TEXT("Story.MissionDone"));
	}
	ChooseMission();
	PublishView();
}

void UDabdabaStoryComponent::ChooseMission()
{
	const UDabdabaStoryDirector* Director = GetDirector();
	const UDabdabaStoryMissionDefinition* Next = Director && Saved.bIsHero ? Director->FindNext(Saved.Done, false) : nullptr;
	if (Next != Mission)
	{
		Mission = Next;
		Reached.clear();
		bDirty = false;
		ObjectiveId = NAME_None;
		bHasCheckpoint = false;
		if (LentVehicle.IsValid() && LentVehicle->GetOccupantCount() == 0)
		{
			LentVehicle->Destroy();
		}
	}
	if (!Mission)
	{
		return;
	}
	const TMap<FName, int32>* Counts = Saved.Active.Find(Mission->MissionId);
	if (!Counts)
	{
		// The next mission starts by itself; nothing happens until the player goes to its first place.
		bBusy = true;
		const TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(CharacterId);
		Payload->SetStringField(TEXT("mission_id"), Mission->MissionId.ToString());
		DabdabaGameplay::CallServerRpc(this, TEXT("srv_campaign_start"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
		{
			HandleState(Result, true);
		}));
		return;
	}
	for (const TPair<FName, int32>& Count : *Counts)
	{
		// Something may have happened here while the call was on its way, so the larger count is the true one.
		int& Here = Reached[StoryComponentPrivate::ToStd(Count.Key)];
		Here = FMath::Max(Here, Count.Value);
	}
	const StoryRules::FStoryMission MissionRules = Mission->ToRules();
	const int32 Index = StoryRules::CurrentObjective(MissionRules, Reached);
	EnterObjective(Index >= 0 ? StoryComponentPrivate::ToName(MissionRules.Objectives[static_cast<size_t>(Index)].Id) : FName());
}

void UDabdabaStoryComponent::EnterObjective(FName NewObjective)
{
	if (NewObjective == ObjectiveId)
	{
		return;
	}
	// Where to go back to after being seen: the place of the last thing that was finished.
	const ADabdabaCharacter* Body = GetBody();
	const FDabdabaStoryObjective* Finished = Mission->FindObjective(ObjectiveId);
	if (Body && (!bHasCheckpoint || (Finished && Finished->bCheckpoint)))
	{
		Checkpoint = Body->GetActorLocation();
		bHasCheckpoint = true;
	}
	ObjectiveId = NewObjective;
	ObjectiveSince = GetWorld()->GetTimeSeconds();
	bSceneAsked = false;
	bSceneHeard = false;
	WitnessSeconds = 0.f;
	UsedPoints.Reset();
	Watched.Reset();
	NextPoll = 0.0;
	const FDabdabaStoryObjective* Objective = Mission->FindObjective(ObjectiveId);
	if (!Objective)
	{
		return;
	}
	if (!Objective->Scene.IsNone() && Objective->SceneMoment == EDabdabaStorySceneMoment::Start)
	{
		bSceneAsked = true;
		bSceneHeard = true; // the player works while the others talk
		ClientPlayScene(Mission->MissionId, Objective->Scene, NAME_None);
	}
	if (Objective->Kind == EDabdabaStoryObjectiveKind::Drive)
	{
		ProvideVehicle(*Objective);
	}
	const UDabdabaStoryDirector* Director = GetDirector();
	const bool bNeedsPlace = Objective->Kind != EDabdabaStoryObjectiveKind::Event && Objective->Kind != EDabdabaStoryObjectiveKind::History;
	if (bNeedsPlace && Director && Director->FindPoints(Objective->Target).Num() == 0)
	{
		UE_LOG(LogDabdabaStory, Error, TEXT("The level has no story point '%s' for %s"), *Objective->Target.ToString(), *ObjectiveId.ToString());
	}
}

void UDabdabaStoryComponent::SendProgress()
{
	const FDabdabaStoryObjective* Objective = Mission ? Mission->FindObjective(ObjectiveId) : nullptr;
	const double Now = GetWorld()->GetTimeSeconds();
	if (!bDirty || bBusy || !Objective || Now < NextSend)
	{
		return;
	}
	const int32 Count = Reached[StoryComponentPrivate::ToStd(ObjectiveId)];
	if (Count >= Objective->Count && Now - ObjectiveSince < Objective->MinSeconds + StoryComponentPrivate::ClockRoomSeconds)
	{
		return;
	}
	bBusy = true;
	bDirty = false;
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(CharacterId);
	Payload->SetStringField(TEXT("mission_id"), Mission->MissionId.ToString());
	Payload->SetStringField(TEXT("objective_id"), ObjectiveId.ToString());
	Payload->SetNumberField(TEXT("count"), Count);
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_campaign_objective"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		if (!Result.bOk && Result.Reason == TEXT("story_too_fast"))
		{
			bDirty = true;
		}
		HandleState(Result, false);
	}));
}

// ---- Server: objectives --------------------------------------------------------------------------------------------

void UDabdabaStoryComponent::TickServer(float DeltaSeconds)
{
	if (CharacterId.IsEmpty() || !Saved.bIsHero)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Mission)
	{
		if (NextPoll > 0.0 && Now >= NextPoll)
		{
			NextPoll = 0.0;
			Load();
		}
		return;
	}
	const FDabdabaStoryObjective* Objective = Mission->FindObjective(ObjectiveId);
	if (Objective && Reached[StoryComponentPrivate::ToStd(ObjectiveId)] < Objective->Count)
	{
		TickObjective(*Objective, DeltaSeconds);
	}
	SendProgress();
	PublishView();
}

void UDabdabaStoryComponent::TickObjective(const FDabdabaStoryObjective& Objective, float DeltaSeconds)
{
	ADabdabaCharacter* Body = GetBody();
	UDabdabaStoryDirector* Director = GetDirector();
	if (!Body || !Director || Body->IsDowned())
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (bSceneAsked && !bSceneHeard)
	{
		// The scene is playing. It counts once it has been heard, or when it cannot still be running.
		if (Now < SceneLimit)
		{
			return;
		}
		bSceneHeard = true;
	}
	const FVector Here = Body->GetCurrentVehicle() ? Body->GetCurrentVehicle()->GetActorLocation() : Body->GetActorLocation();
	switch (Objective.Kind)
	{
	case EDabdabaStoryObjectiveKind::Reach:
	case EDabdabaStoryObjectiveKind::StealthAvoid:
	{
		if (Objective.Kind == EDabdabaStoryObjectiveKind::StealthAvoid)
		{
			TickGuards(Objective, DeltaSeconds);
		}
		const ADabdabaStoryPoint* Point = Director->FindPoint(Objective.Target);
		if (Point && (bSceneAsked || Point->Contains(Here)))
		{
			Arrive(Objective);
		}
		break;
	}
	case EDabdabaStoryObjectiveKind::Drive:
	{
		const ADabdabaVehiclePawn* Vehicle = Cast<ADabdabaVehiclePawn>(Body->GetCurrentVehicle());
		const ADabdabaStoryPoint* Gate = Director->FindPoint(Objective.Target, Reached[StoryComponentPrivate::ToStd(ObjectiveId)]);
		if (Vehicle && Vehicle->GetDriver() == Body && Gate && Gate->Contains(Here))
		{
			AddProgress(Objective, 1);
		}
		break;
	}
	case EDabdabaStoryObjectiveKind::Witness:
	{
		const ADabdabaStoryPoint* Point = Director->FindPoint(Objective.Target);
		if (Point && Point->Contains(Here))
		{
			if (!bSceneAsked && !Objective.Scene.IsNone())
			{
				bSceneAsked = true;
				bSceneHeard = true; // watching is the task, so the time spent here decides
				ClientPlayScene(Mission->MissionId, Objective.Scene, NAME_None);
			}
			WitnessSeconds += DeltaSeconds;
			if (WitnessSeconds >= Objective.DurationSeconds)
			{
				AddProgress(Objective, 1);
			}
		}
		break;
	}
	case EDabdabaStoryObjectiveKind::Event:
		// Renting a room happens between the phone and Nakama, so this server has to ask.
		if (Objective.Target == StoryComponentPrivate::RoomRented && !bBusy && Now >= NextPoll)
		{
			NextPoll = Now + StoryComponentPrivate::RoomPollSeconds;
			DabdabaGameplay::CallServerRpc(this, TEXT("srv_campaign_load"), DabdabaGameplay::CharacterPayload(CharacterId), FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
			{
				const TSharedPtr<FJsonObject>* Facts = nullptr;
				bool bRented = false;
				if (Result.bOk && Result.Payload.IsValid() && Result.Payload->TryGetObjectField(TEXT("facts"), Facts))
				{
					(*Facts)->TryGetBoolField(TEXT("room_rented"), bRented);
				}
				if (bRented)
				{
					ReportEvent(StoryComponentPrivate::RoomRented);
				}
			}));
		}
		break;
	default:
		// Speak, interact, gather and choose advance when the player uses the point.
		if (bSceneAsked)
		{
			Arrive(Objective);
		}
		break;
	}
}

void UDabdabaStoryComponent::TickGuards(const FDabdabaStoryObjective& Objective, float DeltaSeconds)
{
	const ADabdabaCharacter* Body = GetBody();
	const TArray<ADabdabaStoryGuard*> Guards = GetDirector()->FindGuards(Objective.Target);
	float Highest = 0.f;
	for (const ADabdabaStoryGuard* Guard : Guards)
	{
		dabdaba::rules::history::FStealthState& State = Watched.FindOrAdd(Guard->GetFName());
		if (Guard->Observe(*Body, State, DeltaSeconds))
		{
			SendBack();
			return;
		}
		Highest = FMath::Max(Highest, static_cast<float>(State.Suspicion));
	}
	View.Suspicion = FMath::RoundToFloat(FMath::Min(Highest, 1.f) * 20.f) / 20.f;
}

void UDabdabaStoryComponent::SendBack()
{
	StoryRules::FailBack(Mission->ToRules(), Reached);
	Watched.Reset();
	View.Suspicion = 0.f;
	if (ADabdabaCharacter* Body = GetBody(); Body && bHasCheckpoint)
	{
		Body->TeleportTo(Checkpoint, Body->GetActorRotation());
	}
	ClientNotice(TEXT("Story.Seen"));
}

void UDabdabaStoryComponent::Arrive(const FDabdabaStoryObjective& Objective)
{
	const bool bHasScene = !Objective.Scene.IsNone() && Objective.SceneMoment == EDabdabaStorySceneMoment::Arrive;
	if (bHasScene && !bSceneAsked)
	{
		bSceneAsked = true;
		bSceneHeard = false;
		SceneLimit = GetWorld()->GetTimeSeconds() + GetDirector()->GetScene(Mission->MissionId, Objective.Scene).Num() * StoryComponentPrivate::LongestLineSeconds;
		ClientPlayScene(Mission->MissionId, Objective.Scene, Objective.Id);
		return;
	}
	if (bHasScene && !bSceneHeard)
	{
		return;
	}
	if (Objective.Kind != EDabdabaStoryObjectiveKind::Choose)
	{
		AddProgress(Objective, 1);
	}
}

void UDabdabaStoryComponent::AddProgress(const FDabdabaStoryObjective& Objective, int32 Amount)
{
	if (StoryRules::AddProgress(Mission->ToRules(), Reached, StoryComponentPrivate::ToStd(Objective.Id), Amount) >= 0)
	{
		bDirty = true;
	}
}

void UDabdabaStoryComponent::ReportEvent(FName EventId)
{
	const FDabdabaStoryObjective* Objective = Mission ? Mission->FindObjective(ObjectiveId) : nullptr;
	if (Objective && Objective->Kind == EDabdabaStoryObjectiveKind::Event && Objective->Target == EventId && Reached[StoryComponentPrivate::ToStd(ObjectiveId)] < Objective->Count)
	{
		AddProgress(*Objective, 1);
	}
}

void UDabdabaStoryComponent::ProvideVehicle(const FDabdabaStoryObjective& Objective)
{
	const ADabdabaCharacter* Body = GetBody();
	if (!Body || Body->GetCurrentVehicle() || LentVehicle.IsValid())
	{
		return;
	}
	// The vehicle waits at the nearest point that has one. It belongs to the player, so taking it is never theft.
	const ADabdabaStoryPoint* Best = nullptr;
	for (const FName PointId : {FName(TEXT("story_auto_stand")), Objective.Target})
	{
		for (const ADabdabaStoryPoint* Point : GetDirector()->FindPoints(PointId))
		{
			if (!Point->VehicleRow.IsNone() && (!Best || FVector::DistSquared(Point->GetActorLocation(), Body->GetActorLocation()) < FVector::DistSquared(Best->GetActorLocation(), Body->GetActorLocation())))
			{
				Best = Point;
			}
		}
	}
	if (Best)
	{
		LentVehicle = ADabdabaVehiclePawn::SpawnVehicle(GetWorld(), Best->VehicleRow, FString(), Best->GetActorTransform(), CharacterId);
	}
}

void UDabdabaStoryComponent::ServerUse_Implementation(ADabdabaStoryPoint* Point)
{
	const ADabdabaCharacter* Body = GetBody();
	const FDabdabaStoryObjective* Objective = Mission ? Mission->FindObjective(ObjectiveId) : nullptr;
	if (!IsValid(Point) || !Body || Body->IsDowned() || !Objective || !Point->IsInReach(Body->GetActorLocation()))
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Objective->Kind == EDabdabaStoryObjectiveKind::Event)
	{
		if (!Point->EventId.IsNone() && Point->EventId == Objective->Target && Now >= NextEvent)
		{
			NextEvent = Now + StoryComponentPrivate::EventGapSeconds;
			ReportEvent(Point->EventId);
		}
		return;
	}
	if (Point->PointId != Objective->Target || !UDabdabaStoryMissionDefinition::IsUsed(Objective->Kind) || Reached[StoryComponentPrivate::ToStd(ObjectiveId)] >= Objective->Count)
	{
		return;
	}
	if (Objective->Kind == EDabdabaStoryObjectiveKind::Gather)
	{
		bool bUsedAlready = false;
		UsedPoints.Add(Point->Index, &bUsedAlready);
		if (!bUsedAlready)
		{
			AddProgress(*Objective, 1);
		}
		return;
	}
	if (Objective->Kind == EDabdabaStoryObjectiveKind::Choose)
	{
		ClientOfferChoice(Objective->Target);
		return;
	}
	Arrive(*Objective);
}

void UDabdabaStoryComponent::ServerChoose_Implementation(FName OptionId)
{
	const FDabdabaStoryObjective* Objective = Mission ? Mission->FindObjective(ObjectiveId) : nullptr;
	if (!Objective || Objective->Kind != EDabdabaStoryObjectiveKind::Choose || bBusy || OptionId.IsNone())
	{
		return;
	}
	// Nakama knows the options and refuses a second answer to a permanent choice.
	bBusy = true;
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(CharacterId);
	Payload->SetStringField(TEXT("choice_id"), Objective->Target.ToString());
	Payload->SetStringField(TEXT("option_id"), OptionId.ToString());
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_campaign_choice"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		const FName Asked = ObjectiveId;
		HandleState(Result, false);
		const FDabdabaStoryObjective* Chosen = Result.bOk && Mission && ObjectiveId == Asked ? Mission->FindObjective(ObjectiveId) : nullptr;
		if (Chosen)
		{
			AddProgress(*Chosen, 1);
		}
	}));
}

void UDabdabaStoryComponent::ServerSceneDone_Implementation(FName InObjectiveId)
{
	if (bSceneAsked && InObjectiveId == ObjectiveId)
	{
		bSceneHeard = true;
	}
}

void UDabdabaStoryComponent::PublishView()
{
	const UDabdabaStoryDirector* Director = GetDirector();
	const ADabdabaCharacter* Body = GetBody();
	if (!Director || !Body)
	{
		return;
	}
	FDabdabaStoryView Now;
	Now.bActive = Saved.bIsHero;
	Now.bOnlineCity = Saved.bOnlineCity;
	Now.bBahiApp = Saved.bBahiApp;
	Now.Done = Saved.Done;
	Now.Pages = Saved.Pages;
	const UDabdabaStoryMissionDefinition* Chapter = Saved.bIsHero ? Director->FindNext(Saved.Done, true) : nullptr;
	Now.OpenChapter = Chapter ? Chapter->MissionId : FName();
	const FDabdabaStoryObjective* Objective = Mission ? Mission->FindObjective(ObjectiveId) : nullptr;
	if (Objective)
	{
		Now.MissionId = Mission->MissionId;
		Now.ObjectiveId = ObjectiveId;
		Now.Progress = Reached[StoryComponentPrivate::ToStd(ObjectiveId)];
		Now.Suspicion = Objective->Kind == EDabdabaStoryObjectiveKind::StealthAvoid ? View.Suspicion : 0.f;
		if (Objective->Kind == EDabdabaStoryObjectiveKind::Drive)
		{
			if (const ADabdabaStoryPoint* Gate = Director->FindPoint(Objective->Target, Now.Progress))
			{
				Now.bHasTarget = true;
				Now.Target = LentVehicle.IsValid() && !Body->GetCurrentVehicle() ? LentVehicle->GetActorLocation() : Gate->GetActorLocation();
			}
		}
		else
		{
			// The nearest place that still counts. Places do not move, so this changes only when the nearest one does.
			for (const ADabdabaStoryPoint* Point : Director->FindPoints(Objective->Target))
			{
				if (!UsedPoints.Contains(Point->Index) && (!Now.bHasTarget || FVector::DistSquared(Point->GetActorLocation(), Body->GetActorLocation()) < FVector::DistSquared(Now.Target, Body->GetActorLocation())))
				{
					Now.bHasTarget = true;
					Now.Target = Point->GetActorLocation();
				}
			}
		}
	}
	const bool bChanged = !View.IsSameStep(Now);
	View = Now;
	if (bChanged)
	{
		OnRep_View();
	}
}

// ---- Owning client -------------------------------------------------------------------------------------------------

void UDabdabaStoryComponent::OnRep_View()
{
	OnStoryChanged.Broadcast();
}

FText UDabdabaStoryComponent::GetObjectiveText() const
{
	const FDabdabaStoryObjective* Objective = View.bActive ? GetObjective() : nullptr;
	if (!Objective)
	{
		return FText::GetEmpty();
	}
	const FText Title = DabdabaText::Get(Objective->TitleKey());
	return Objective->Count > 1 ? DabdabaText::Format(TEXT("Story.Count"), Title, View.Progress, Objective->Count) : Title;
}

float UDabdabaStoryComponent::GetDistanceM() const
{
	const ADabdabaCharacter* Body = GetBody();
	return Body && View.bHasTarget ? static_cast<float>(FVector::Dist(Body->GetActorLocation(), View.Target) / 100.0) : -1.f;
}

bool UDabdabaStoryComponent::CanUse(const ADabdabaStoryPoint& Point) const
{
	const FDabdabaStoryObjective* Objective = View.bActive && !Scene.IsPlaying() ? GetObjective() : nullptr;
	if (!Objective || View.Progress >= Objective->Count)
	{
		return false;
	}
	return Objective->Kind == EDabdabaStoryObjectiveKind::Event
		? !Point.EventId.IsNone() && Point.EventId == Objective->Target
		: UDabdabaStoryMissionDefinition::IsUsed(Objective->Kind) && Point.PointId == Objective->Target;
}

FText UDabdabaStoryComponent::GetUseLabel() const
{
	const FDabdabaStoryObjective* Objective = GetObjective();
	if (!Objective)
	{
		return FText::GetEmpty();
	}
	switch (Objective->Kind)
	{
	case EDabdabaStoryObjectiveKind::Speak: return DabdabaText::Get(TEXT("Story.Talk"));
	case EDabdabaStoryObjectiveKind::Gather: return DabdabaText::Get(TEXT("Story.Look"));
	case EDabdabaStoryObjectiveKind::Choose: return DabdabaText::Get(TEXT("Story.Decide"));
	case EDabdabaStoryObjectiveKind::Event: return DabdabaText::Get(TEXT("Story.Pass"));
	default: return DabdabaText::Get(TEXT("Story.Use"));
	}
}

void UDabdabaStoryComponent::ClientNotice_Implementation(const FString& TextKey)
{
	if (!TextKey.IsEmpty())
	{
		OnNotice.Broadcast(DabdabaText::Get(TextKey));
	}
}

void UDabdabaStoryComponent::ClientOfferChoice_Implementation(FName ChoiceId)
{
	OnChoiceOffered.Broadcast(ChoiceId);
}

void UDabdabaStoryComponent::ClientPlayScene_Implementation(FName MissionId, FName SceneId, FName InObjectiveId)
{
	// Scenes wait for each other, so two people never talk at once.
	SceneQueue.Emplace(MissionId, SceneId, InObjectiveId);
	UDabdabaStoryDirector* Director = GetDirector();
	if (Director && SceneId == StoryComponentPrivate::PresentLullabyScene)
	{
		Director->PlayLullaby(StoryComponentPrivate::PresentLullaby);
	}
}

void UDabdabaStoryComponent::TickClient(float DeltaSeconds)
{
	if (Scene.IsPlaying())
	{
		if (Scene.Advance(DeltaSeconds))
		{
			SpeakCurrentLine();
		}
		return;
	}
	const UDabdabaStoryDirector* Director = GetDirector();
	const ADabdabaCharacter* Body = GetBody();
	if (SceneQueue.Num() == 0 || !Director || !Body || !Body->GetAppearance())
	{
		return;
	}
	const TTuple<FName, FName, FName> Next = SceneQueue[0];
	SceneQueue.RemoveAt(0);
	SceneObjective = Next.Get<2>();
	HeroVoice = Body->GetAppearance()->GetAppearance().Voice;
	SceneGrammar = UDabdabaAncestorLibrary::GrammarOfVoice(this, HeroVoice);
	const ADabdabaPlayerState* PlayerState = Body->GetDabdabaPlayerState();
	const std::string HeroName = PlayerState ? std::string(TCHAR_TO_UTF8(*PlayerState->GetPublicName().ToString())) : std::string();

	SceneLines.Reset();
	std::vector<StoryRules::FScenePlayer::FCue> Cues;
	for (const UDabdabaStoryDirector::FLine& Line : Director->GetScene(Next.Get<0>(), Next.Get<1>()))
	{
		const std::string Key = StoryRules::VariantKey("Line." + StoryComponentPrivate::ToStd(Line.Id), SceneGrammar);
		const std::string Words = StoryRules::FillLine(TCHAR_TO_UTF8(*DabdabaText::Get(FString(UTF8_TO_TCHAR(Key.c_str()))).ToString()), HeroName);
		SceneLines.Add(Line.Id.ToString(), {Line.Speaker, FString(UTF8_TO_TCHAR(Words.c_str()))});
		StoryRules::FScenePlayer::FCue Cue;
		Cue.LineId = StoryComponentPrivate::ToStd(Line.Id);
		Cue.Seconds = StoryRules::ReadingSeconds(Words);
		Cues.push_back(Cue);
	}
	Scene.Start(std::move(Cues));
	SpeakCurrentLine();
}

void UDabdabaStoryComponent::SpeakCurrentLine()
{
	const StoryRules::FScenePlayer::FCue* Cue = Scene.Current();
	if (!Cue)
	{
		if (!SceneObjective.IsNone())
		{
			ServerSceneDone(SceneObjective);
			SceneObjective = NAME_None;
		}
		return;
	}
	const FLineToSpeak* Line = SceneLines.Find(FString(UTF8_TO_TCHAR(Cue->LineId.c_str())));
	if (!Line)
	{
		return;
	}
	if (UDabdabaStoryDirector* Director = GetDirector())
	{
		const std::string Path = StoryRules::VoicePath(Cue->LineId, StoryComponentPrivate::ToStd(Line->Speaker), StoryComponentPrivate::ToStd(HeroVoice), SceneGrammar);
		// A recording longer than the reading time keeps its line on screen until it ends.
		Scene.HoldCurrent(Director->PlayVoice(FString(UTF8_TO_TCHAR(Path.c_str()))));
	}
	OnLine.Broadcast(DabdabaText::Get(TEXT("Speaker.") + Line->Speaker.ToString()), FText::FromString(Line->Words), static_cast<float>(Scene.Current()->Seconds));
}

void UDabdabaStoryComponent::SkipLine()
{
	if (Scene.Skip())
	{
		SpeakCurrentLine();
	}
}

// ---- Test builds ---------------------------------------------------------------------------------------------------

void UDabdabaStoryComponent::DebugJump(const FString& CompleteThrough)
{
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(CharacterId);
	if (!CompleteThrough.IsEmpty())
	{
		Payload->SetStringField(TEXT("complete_through"), CompleteThrough);
	}
	// Refused by the backend unless DABDABA_STORY_DEBUG is on there.
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_campaign_debug"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		if (Result.bOk)
		{
			Saved = FDabdabaStoryState();
			Mission = nullptr;
		}
		HandleState(Result, false);
	}));
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaStoryCommand(
	TEXT("Dabdaba.Story"),
	TEXT("Dabdaba.Story: prints every player's place in the story. Dabdaba.Story reset | Dabdaba.Story through <mission_id> (server; needs DABDABA_STORY_DEBUG=on in Nakama)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			UDabdabaStoryComponent* Story = It->Get() ? It->Get()->FindComponentByClass<UDabdabaStoryComponent>() : nullptr;
			if (!Story)
			{
				continue;
			}
			const bool bReset = Args.Num() == 1 && Args[0] == TEXT("reset");
			const bool bThrough = Args.Num() == 2 && Args[0] == TEXT("through");
			if ((bReset || bThrough) && It->Get()->HasAuthority())
			{
				Story->DebugJump(bThrough ? Args[1] : FString());
				continue;
			}
			const FDabdabaStoryView& View = Story->GetView();
			UE_LOG(LogDabdabaStory, Display, TEXT("%s: mission %s, objective %s (%d), chapter %s, %d done, online city %s"), *GetNameSafe(It->Get()), *View.MissionId.ToString(),
				*View.ObjectiveId.ToString(), View.Progress, *View.OpenChapter.ToString(), View.Done.Num(), View.bOnlineCity ? TEXT("open") : TEXT("closed"));
		}
	}));
#endif
