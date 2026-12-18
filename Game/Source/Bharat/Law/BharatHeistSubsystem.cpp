// Copyright [Working title]. All rights reserved.

#include "Law/BharatHeistSubsystem.h"

#include "Character/BharatCharacter.h"
#include "Character/BharatProgressionComponent.h"
#include "Combat/BharatCombatComponent.h"
#include "Economy/BharatEconomyTypes.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Law/BharatArrestComponent.h"
#include "Law/BharatCrimeComponent.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatHeistStageTrigger.h"
#include "Law/BharatLawSubsystem.h"
#include "Law/BharatLawTypes.h"
#include "Net/BharatPlayerState.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "BharatHeist"

namespace
{
	constexpr float HeistTickS = 0.5f;

	FText HeistStartText(bharat::rules::EHeistStartCheck Check, const bharat::rules::FHeistRules& Rules)
	{
		using bharat::rules::EHeistStartCheck;
		switch (Check)
		{
		case EHeistStartCheck::AlreadyRunning: return LOCTEXT("Running", "Another crew is already on this job.");
		case EHeistStartCheck::CrewTooSmall: return FText::Format(LOCTEXT("Small", "You need at least {0} people."), Rules.CrewMin);
		case EHeistStartCheck::CrewTooLarge: return FText::Format(LOCTEXT("Large", "No more than {0} people."), Rules.CrewMax);
		case EHeistStartCheck::CrewLevelTooLow: return FText::Format(LOCTEXT("Level", "Everyone must be level {0} or higher."), Rules.MinCrewLevel);
		case EHeistStartCheck::NotEnoughPolice: return FText::Format(LOCTEXT("Police", "At least {0} police players must be on duty. No risk, no heist."), Rules.MinPoliceOnline);
		case EHeistStartCheck::OnCooldown: return LOCTEXT("Cooldown", "The shop has nothing to steal yet. Come back in a few days.");
		case EHeistStartCheck::NoStages: return LOCTEXT("NoStages", "This job is not ready.");
		default: return FText::GetEmpty();
		}
	}
}

bool UBharatHeistSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UBharatHeistSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client)
	{
		InWorld.GetTimerManager().SetTimer(TickTimer, FTimerDelegate::CreateUObject(this, &UBharatHeistSubsystem::TickHeists), HeistTickS, true);
	}
}

void UBharatHeistSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TickTimer);
	}
	Crews.Reset();
	Super::Deinitialize();
}

double UBharatHeistSubsystem::NowS() const
{
	return GetWorld()->GetTimeSeconds();
}

FString UBharatHeistSubsystem::StageOf(const FCrew& Crew)
{
	return UTF8_TO_TCHAR(bharat::rules::CurrentHeistStage(Crew.Rules, Crew.Run).c_str());
}

void UBharatHeistSubsystem::RegisterTrigger(ABharatHeistStageTrigger* Trigger)
{
	Triggers.AddUnique(Trigger);
}

void UBharatHeistSubsystem::UnregisterTrigger(ABharatHeistStageTrigger* Trigger)
{
	Triggers.Remove(Trigger);
}

const ABharatHeistStageTrigger* UBharatHeistSubsystem::FindTrigger(FName HeistId, const FString& Stage) const
{
	for (const TWeakObjectPtr<ABharatHeistStageTrigger>& Trigger : Triggers)
	{
		if (Trigger.IsValid() && Trigger->HeistId == HeistId && Trigger->Stage == FName(*Stage))
		{
			return Trigger.Get();
		}
	}
	return nullptr;
}

float UBharatHeistSubsystem::GetStageSeconds(const FString& Stage) const
{
	if (Stage == TEXT("scout"))
	{
		return FBharatTuning::Get(this, TEXT("heist.scout_seconds"));
	}
	if (Stage == TEXT("entry"))
	{
		return FBharatTuning::Get(this, TEXT("heist.entry_seconds"));
	}
	if (Stage == TEXT("vault"))
	{
		return FBharatTuning::Get(this, TEXT("heist.vault_seconds"));
	}
	return 0.f;
}

UBharatHeistSubsystem::FCrew* UBharatHeistSubsystem::FindCrewOf(const ABharatCharacter* Character)
{
	return Crews.FindByPredicate([Character](const FCrew& Crew)
	{
		return Character && Crew.Members.ContainsByPredicate([Character](const TWeakObjectPtr<ABharatCharacter>& Member) { return Member.Get() == Character; });
	});
}

UBharatHeistSubsystem::FCrew* UBharatHeistSubsystem::FindCrew(int32 Serial)
{
	return Crews.FindByPredicate([Serial](const FCrew& Crew) { return Crew.Serial == Serial; });
}

bool UBharatHeistSubsystem::IsHeistRunning(FName HeistId) const
{
	return Crews.ContainsByPredicate([HeistId](const FCrew& Crew) { return Crew.bRunning && Crew.HeistId == HeistId; });
}

void UBharatHeistSubsystem::PlanHeist(ABharatCharacter* Leader, FName HeistId)
{
	const FBharatHeistRow* Row = BharatLaw::FindHeist(this, HeistId);
	if (!Leader || !Row || FindCrewOf(Leader))
	{
		return;
	}
	FCrew& Crew = Crews.AddDefaulted_GetRef();
	Crew.Serial = NextSerial++;
	Crew.HeistId = HeistId;
	Crew.Leader = Leader;
	Crew.Members.Add(Leader);
	Crew.Rules = BharatLaw::ToHeistRules(*Row, BharatEconomy::GetEconomyRules(this).TimeRealSecondsPerGameDay);
	Publish(Crew, LOCTEXT("Planned", "Pick your crew."));
}

void UBharatHeistSubsystem::Invite(ABharatCharacter* Leader, ABharatCharacter* Player)
{
	FCrew* Crew = FindCrewOf(Leader);
	if (!Crew || Crew->Leader.Get() != Leader || Crew->bRunning || !Player || !BharatGameplay::IsPlayerPawn(Player) || FindCrewOf(Player)
		|| Crew->Members.Num() >= Crew->Rules.CrewMax || Crew->Invited.Contains(Player))
	{
		return;
	}
	Crew->Invited.Add(Player);
	const ABharatPlayerState* LeaderState = BharatGameplay::GetBharatPlayerState(Leader);
	if (UBharatCrimeComponent* Component = UBharatCrimeComponent::Get(Player))
	{
		Component->ClientHeistInvite(LeaderState ? LeaderState->GetPublicName() : FText::GetEmpty(), Crew->HeistId);
	}
}

void UBharatHeistSubsystem::AnswerInvite(ABharatCharacter* Player, bool bAccept)
{
	for (FCrew& Crew : Crews)
	{
		if (Crew.Invited.Remove(Player) > 0)
		{
			if (bAccept && !Crew.bRunning && !FindCrewOf(Player) && Crew.Members.Num() < Crew.Rules.CrewMax)
			{
				Crew.Members.Add(Player);
				Publish(Crew, LOCTEXT("Joined", "The crew has grown."));
			}
			return;
		}
	}
}

void UBharatHeistSubsystem::StartHeist(ABharatCharacter* Leader)
{
	FCrew* Crew = FindCrewOf(Leader);
	const UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	if (!Crew || Crew->Leader.Get() != Leader || Crew->bRunning || !Law)
	{
		return;
	}
	std::vector<int> Levels;
	for (const TWeakObjectPtr<ABharatCharacter>& Member : Crew->Members)
	{
		const UBharatProgressionComponent* Progression = BharatGameplay::GetProgression(Member.Get());
		Levels.push_back(Progression ? Progression->GetLevel() : 1);
	}
	const bharat::rules::EHeistStartCheck Check = bharat::rules::CanStartHeist(Crew->Rules, Levels, Law->GetOnDutyPoliceCount(),
		static_cast<double>(LastCompletedUnix.FindRef(Crew->HeistId)), static_cast<double>(BharatGameplay::NowUnix(this)), IsHeistRunning(Crew->HeistId));
	if (Check != bharat::rules::EHeistStartCheck::Ok)
	{
		Publish(*Crew, HeistStartText(Check, Crew->Rules));
		return;
	}
	Crew->bRunning = true;
	Crew->Run = bharat::rules::FHeistRun();
	Crew->StageHeldS = 0.0;
	Crew->StageStartedS = NowS();
	Crew->Invited.Reset();
	Publish(*Crew, LOCTEXT("Started", "The job is on. Scout the shop."));
	OnStageStarted.Broadcast(Crew->HeistId, StageOf(*Crew));
}

void UBharatHeistSubsystem::RemoveMember(ABharatCharacter* Member)
{
	FCrew* Crew = FindCrewOf(Member);
	if (!Crew)
	{
		return;
	}
	Crew->Members.RemoveAll([Member](const TWeakObjectPtr<ABharatCharacter>& Other) { return !Other.IsValid() || Other.Get() == Member; });
	if (UBharatCrimeComponent* Component = UBharatCrimeComponent::Get(Member))
	{
		Component->SetHeistView(FBharatHeistView());
	}
	// Nakama pays only a crew of legal size, so a running heist that fell below it can no longer succeed.
	if (Crew->bRunning && Crew->Members.Num() < Crew->Rules.CrewMin)
	{
		Finish(*Crew, false, LOCTEXT("TooFew", "Too few of you are left. The job is off."));
		return;
	}
	if (Crew->Members.Num() == 0)
	{
		Finish(*Crew, false, FText::GetEmpty());
		return;
	}
	if (!Crew->Leader.IsValid() || Crew->Leader.Get() == Member)
	{
		Crew->Leader = Crew->Members[0];
	}
	Publish(*Crew, LOCTEXT("Left", "Someone left the crew."));
}

void UBharatHeistSubsystem::TickHeists()
{
	TArray<int32> Running;
	TArray<TWeakObjectPtr<ABharatCharacter>> Out;
	for (const FCrew& Crew : Crews)
	{
		if (!Crew.bRunning)
		{
			continue;
		}
		Running.Add(Crew.Serial);
		for (const TWeakObjectPtr<ABharatCharacter>& Member : Crew.Members)
		{
			const UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(Member.Get());
			if (Member.IsValid() && (Member->IsDowned() || (Arrest && (Arrest->IsCuffed() || Arrest->IsJailed()))))
			{
				Out.Add(Member);
			}
		}
	}
	for (const TWeakObjectPtr<ABharatCharacter>& Member : Out)
	{
		RemoveMember(Member.Get());
	}
	// By serial: finishing one crew moves the others in the array.
	for (const int32 Serial : Running)
	{
		if (FCrew* Crew = FindCrew(Serial))
		{
			TickCrew(*Crew, HeistTickS);
		}
	}
}

void UBharatHeistSubsystem::TickCrew(FCrew& Crew, double DeltaS)
{
	const FString Stage = StageOf(Crew);
	const ABharatHeistStageTrigger* Trigger = FindTrigger(Crew.HeistId, Stage);
	if (!Trigger)
	{
		UE_LOG(LogBharatLaw, Error, TEXT("Heist %s has no stage trigger '%s' in the level (docs/manual/WS-F.md)"), *Crew.HeistId.ToString(), *Stage);
		Finish(Crew, false, LOCTEXT("NoPlace", "The job fell through."));
		return;
	}
	int32 Present = 0;
	bool bEveryoneArmed = true;
	for (const TWeakObjectPtr<ABharatCharacter>& Member : Crew.Members)
	{
		Present += Trigger->Contains(Member.Get()) ? 1 : 0;
		const UBharatCombatComponent* Combat = UBharatCombatComponent::Get(Member.Get());
		bEveryoneArmed &= Combat && Combat->GetAvailableWeapons().Num() > 0;
	}
	const bool bAllHere = Present == Crew.Members.Num();
	if (Stage == TEXT("getaway"))
	{
		if (NowS() - Crew.StageStartedS > FBharatTuning::Get(this, TEXT("heist.getaway_timeout_s")))
		{
			Finish(Crew, false, LOCTEXT("Timeout", "You took too long. The buyer is gone."));
		}
		else if (bAllHere)
		{
			Advance(Crew);
		}
		return;
	}
	if (Stage == TEXT("gear"))
	{
		// Gear is done when the whole crew met at the drop and nobody came empty-handed.
		if (bAllHere && bEveryoneArmed)
		{
			Advance(Crew);
		}
		return;
	}
	// Timed stages go on while someone works on them; leaving pauses the work but keeps the progress.
	if (Present > 0)
	{
		Crew.StageHeldS += DeltaS;
		if (Crew.StageHeldS >= GetStageSeconds(Stage))
		{
			Advance(Crew);
			return;
		}
		Publish(Crew, FText::GetEmpty());
	}
}

void UBharatHeistSubsystem::Advance(FCrew& Crew)
{
	const bool bWasAlerted = Crew.Run.bPoliceAlerted;
	const bharat::rules::EHeistAdvance Result = bharat::rules::AdvanceHeist(Crew.Run, Crew.Rules, bharat::rules::CurrentHeistStage(Crew.Rules, Crew.Run));
	Crew.StageHeldS = 0.0;
	Crew.StageStartedS = NowS();
	if (Result == bharat::rules::EHeistAdvance::Completed)
	{
		Finish(Crew, true, LOCTEXT("Success", "You made it. Split the money and stay quiet."));
		return;
	}
	const bool bAlarm = Crew.Run.bPoliceAlerted && !bWasAlerted;
	const FName HeistId = Crew.HeistId;
	const FString Stage = StageOf(Crew);
	const TArray<TWeakObjectPtr<ABharatCharacter>> Members = Crew.Members;
	Publish(Crew, bAlarm ? LOCTEXT("Alert", "The alarm is ringing. Police are on the way.") : LOCTEXT("Next", "Next stage."));
	OnStageStarted.Broadcast(HeistId, Stage);
	// Last, on a copy of the crew: crime listeners may change the crew list.
	UBharatLawSubsystem* Law = bAlarm ? GetWorld()->GetSubsystem<UBharatLawSubsystem>() : nullptr;
	for (const TWeakObjectPtr<ABharatCharacter>& Member : Members)
	{
		if (Law && Member.IsValid())
		{
			Law->ReportCrime(Member.Get(), TEXT("heist"), Member->GetActorLocation());
		}
	}
}

void UBharatHeistSubsystem::Finish(FCrew& Crew, bool bSuccess, const FText& Message)
{
	const FCrew Done = Crew;
	Crews.RemoveAll([&Done](const FCrew& Other) { return Other.Serial == Done.Serial; });
	FBharatHeistView View;
	View.HeistId = Done.HeistId;
	View.Message = Message;
	for (const TWeakObjectPtr<ABharatCharacter>& Member : Done.Members)
	{
		if (UBharatCrimeComponent* Component = UBharatCrimeComponent::Get(Member.Get()))
		{
			Component->SetHeistView(View);
		}
	}
	if (bSuccess)
	{
		LastCompletedUnix.Add(Done.HeistId, BharatGameplay::NowUnix(this));
		RequestPayout(Done);
	}
	if (Done.bRunning)
	{
		OnHeistFinished.Broadcast(Done.HeistId, bSuccess);
	}
}

void UBharatHeistSubsystem::RequestPayout(const FCrew& Crew)
{
	TArray<TSharedPtr<FJsonValue>> Ids;
	TMap<FString, TWeakObjectPtr<ABharatCharacter>> ById;
	for (const TWeakObjectPtr<ABharatCharacter>& Member : Crew.Members)
	{
		const FString Id = BharatGameplay::GetCharacterId(Member.Get());
		if (!Id.IsEmpty())
		{
			Ids.Add(MakeShared<FJsonValueString>(Id));
			ById.Add(Id, Member);
		}
	}
	const TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(FString());
	Payload->RemoveField(TEXT("character_id"));
	Payload->SetArrayField(TEXT("character_ids"), Ids);
	Payload->SetStringField(TEXT("heist_id"), Crew.HeistId.ToString());
	Payload->SetStringField(TEXT("stage_completed"), UTF8_TO_TCHAR(Crew.Rules.Stages.back().c_str()));
	BharatGameplay::CallServerRpc(this, TEXT("srv_robbery_payout"), Payload, FBharatRpcComplete::CreateLambda([ById](const FBharatRpcResult& Result)
	{
		const FText Title = LOCTEXT("HeistTitle", "The job");
		const TArray<TSharedPtr<FJsonValue>>* Shares = nullptr;
		if (!Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetArrayField(TEXT("shares"), Shares) || !Shares)
		{
			UE_LOG(LogBharatLaw, Warning, TEXT("Heist payout refused: %s"), *Result.Reason);
			for (const TPair<FString, TWeakObjectPtr<ABharatCharacter>>& Pair : ById)
			{
				BharatGameplay::Notify(Pair.Value.Get(), TEXT("Messages"), Title, LOCTEXT("NoBuyer", "The buyer did not pay. The loot was worthless."));
			}
			return;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Shares)
		{
			const TSharedPtr<FJsonObject>* Share = nullptr;
			FString Id;
			double Amount = 0.0;
			if (Value.IsValid() && Value->TryGetObject(Share) && Share && (*Share)->TryGetStringField(TEXT("character_id"), Id) && (*Share)->TryGetNumberField(TEXT("amount"), Amount))
			{
				BharatGameplay::Notify(ById.FindRef(Id).Get(), TEXT("Messages"), Title,
					FText::Format(LOCTEXT("Share", "Your share is ₹{0}."), FText::AsNumber(FMath::RoundToInt64(Amount))));
			}
		}
	}));
}

void UBharatHeistSubsystem::Publish(const FCrew& Crew, const FText& Message) const
{
	FBharatHeistView View;
	View.HeistId = Crew.HeistId;
	View.bRunning = Crew.bRunning;
	View.bPoliceAlerted = Crew.Run.bPoliceAlerted;
	View.Message = Message;
	if (Crew.bRunning)
	{
		View.Stage = StageOf(Crew);
		const float Seconds = GetStageSeconds(View.Stage);
		View.StageProgress = Seconds > 0.f ? FMath::Clamp(static_cast<float>(Crew.StageHeldS) / Seconds, 0.f, 1.f) : 0.f;
	}
	for (const TWeakObjectPtr<ABharatCharacter>& Member : Crew.Members)
	{
		const ABharatPlayerState* State = BharatGameplay::GetBharatPlayerState(Member.Get());
		View.CrewNames.Add(State ? State->GetPublicName() : FText::GetEmpty());
	}
	for (const TWeakObjectPtr<ABharatCharacter>& Member : Crew.Members)
	{
		if (UBharatCrimeComponent* Component = UBharatCrimeComponent::Get(Member.Get()))
		{
			View.bIsLeader = Member == Crew.Leader;
			Component->SetHeistView(View);
		}
	}
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatHeistStatusCommand(
	TEXT("Bharat.Heist.Status"),
	TEXT("Bharat.Heist.Status [HeistId]: whether a heist is running and the on-duty police it needs (server)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UBharatHeistSubsystem* Heists = World ? World->GetSubsystem<UBharatHeistSubsystem>() : nullptr;
		const UBharatLawSubsystem* Law = World ? World->GetSubsystem<UBharatLawSubsystem>() : nullptr;
		const FName HeistId(Args.Num() > 0 ? *Args[0] : TEXT("heist_jeweller"));
		const FBharatHeistRow* Row = BharatLaw::FindHeist(World, HeistId);
		if (Heists && Law && Row)
		{
			UE_LOG(LogBharatLaw, Display, TEXT("%s: running %d, police %d/%d"), *HeistId.ToString(), Heists->IsHeistRunning(HeistId) ? 1 : 0, Law->GetOnDutyPoliceCount(), Row->MinPoliceOnline);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
