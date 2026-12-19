// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaHeistSubsystem.h"

#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaProgressionComponent.h"
#include "Combat/DabdabaCombatComponent.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Law/DabdabaArrestComponent.h"
#include "Law/DabdabaCrimeComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaHeistStageTrigger.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Law/DabdabaLawTypes.h"
#include "Net/DabdabaPlayerState.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "DabdabaHeist"

namespace
{
	constexpr float HeistTickS = 0.5f;

	FText HeistStartText(dabdaba::rules::EHeistStartCheck Check, const dabdaba::rules::FHeistRules& Rules)
	{
		using dabdaba::rules::EHeistStartCheck;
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

bool UDabdabaHeistSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDabdabaHeistSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client)
	{
		InWorld.GetTimerManager().SetTimer(TickTimer, FTimerDelegate::CreateUObject(this, &UDabdabaHeistSubsystem::TickHeists), HeistTickS, true);
	}
}

void UDabdabaHeistSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TickTimer);
	}
	Crews.Reset();
	Super::Deinitialize();
}

double UDabdabaHeistSubsystem::NowS() const
{
	return GetWorld()->GetTimeSeconds();
}

FString UDabdabaHeistSubsystem::StageOf(const FCrew& Crew)
{
	return UTF8_TO_TCHAR(dabdaba::rules::CurrentHeistStage(Crew.Rules, Crew.Run).c_str());
}

void UDabdabaHeistSubsystem::RegisterTrigger(ADabdabaHeistStageTrigger* Trigger)
{
	Triggers.AddUnique(Trigger);
}

void UDabdabaHeistSubsystem::UnregisterTrigger(ADabdabaHeistStageTrigger* Trigger)
{
	Triggers.Remove(Trigger);
}

const ADabdabaHeistStageTrigger* UDabdabaHeistSubsystem::FindTrigger(FName HeistId, const FString& Stage) const
{
	for (const TWeakObjectPtr<ADabdabaHeistStageTrigger>& Trigger : Triggers)
	{
		if (Trigger.IsValid() && Trigger->HeistId == HeistId && Trigger->Stage == FName(*Stage))
		{
			return Trigger.Get();
		}
	}
	return nullptr;
}

float UDabdabaHeistSubsystem::GetStageSeconds(const FString& Stage) const
{
	if (Stage == TEXT("scout"))
	{
		return FDabdabaTuning::Get(this, TEXT("heist.scout_seconds"));
	}
	if (Stage == TEXT("entry"))
	{
		return FDabdabaTuning::Get(this, TEXT("heist.entry_seconds"));
	}
	if (Stage == TEXT("vault"))
	{
		return FDabdabaTuning::Get(this, TEXT("heist.vault_seconds"));
	}
	return 0.f;
}

UDabdabaHeistSubsystem::FCrew* UDabdabaHeistSubsystem::FindCrewOf(const ADabdabaCharacter* Character)
{
	return Crews.FindByPredicate([Character](const FCrew& Crew)
	{
		return Character && Crew.Members.ContainsByPredicate([Character](const TWeakObjectPtr<ADabdabaCharacter>& Member) { return Member.Get() == Character; });
	});
}

UDabdabaHeistSubsystem::FCrew* UDabdabaHeistSubsystem::FindCrew(int32 Serial)
{
	return Crews.FindByPredicate([Serial](const FCrew& Crew) { return Crew.Serial == Serial; });
}

bool UDabdabaHeistSubsystem::IsHeistRunning(FName HeistId) const
{
	return Crews.ContainsByPredicate([HeistId](const FCrew& Crew) { return Crew.bRunning && Crew.HeistId == HeistId; });
}

void UDabdabaHeistSubsystem::PlanHeist(ADabdabaCharacter* Leader, FName HeistId)
{
	const FDabdabaHeistRow* Row = DabdabaLaw::FindHeist(this, HeistId);
	if (!Leader || !Row || FindCrewOf(Leader))
	{
		return;
	}
	FCrew& Crew = Crews.AddDefaulted_GetRef();
	Crew.Serial = NextSerial++;
	Crew.HeistId = HeistId;
	Crew.Leader = Leader;
	Crew.Members.Add(Leader);
	Crew.Rules = DabdabaLaw::ToHeistRules(*Row, DabdabaEconomy::GetEconomyRules(this).TimeRealSecondsPerGameDay);
	Publish(Crew, LOCTEXT("Planned", "Pick your crew."));
}

void UDabdabaHeistSubsystem::Invite(ADabdabaCharacter* Leader, ADabdabaCharacter* Player)
{
	FCrew* Crew = FindCrewOf(Leader);
	if (!Crew || Crew->Leader.Get() != Leader || Crew->bRunning || !Player || !DabdabaGameplay::IsPlayerPawn(Player) || FindCrewOf(Player)
		|| Crew->Members.Num() >= Crew->Rules.CrewMax || Crew->Invited.Contains(Player))
	{
		return;
	}
	Crew->Invited.Add(Player);
	const ADabdabaPlayerState* LeaderState = DabdabaGameplay::GetDabdabaPlayerState(Leader);
	if (UDabdabaCrimeComponent* Component = UDabdabaCrimeComponent::Get(Player))
	{
		Component->ClientHeistInvite(LeaderState ? LeaderState->GetPublicName() : FText::GetEmpty(), Crew->HeistId);
	}
}

void UDabdabaHeistSubsystem::AnswerInvite(ADabdabaCharacter* Player, bool bAccept)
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

void UDabdabaHeistSubsystem::StartHeist(ADabdabaCharacter* Leader)
{
	FCrew* Crew = FindCrewOf(Leader);
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	if (!Crew || Crew->Leader.Get() != Leader || Crew->bRunning || !Law)
	{
		return;
	}
	std::vector<int> Levels;
	for (const TWeakObjectPtr<ADabdabaCharacter>& Member : Crew->Members)
	{
		const UDabdabaProgressionComponent* Progression = DabdabaGameplay::GetProgression(Member.Get());
		Levels.push_back(Progression ? Progression->GetLevel() : 1);
	}
	const dabdaba::rules::EHeistStartCheck Check = dabdaba::rules::CanStartHeist(Crew->Rules, Levels, Law->GetOnDutyPoliceCount(),
		static_cast<double>(LastCompletedUnix.FindRef(Crew->HeistId)), static_cast<double>(DabdabaGameplay::NowUnix(this)), IsHeistRunning(Crew->HeistId));
	if (Check != dabdaba::rules::EHeistStartCheck::Ok)
	{
		Publish(*Crew, HeistStartText(Check, Crew->Rules));
		return;
	}
	Crew->bRunning = true;
	Crew->Run = dabdaba::rules::FHeistRun();
	Crew->StageHeldS = 0.0;
	Crew->StageStartedS = NowS();
	Crew->Invited.Reset();
	Publish(*Crew, LOCTEXT("Started", "The job is on. Scout the shop."));
	OnStageStarted.Broadcast(Crew->HeistId, StageOf(*Crew));
}

void UDabdabaHeistSubsystem::RemoveMember(ADabdabaCharacter* Member)
{
	FCrew* Crew = FindCrewOf(Member);
	if (!Crew)
	{
		return;
	}
	Crew->Members.RemoveAll([Member](const TWeakObjectPtr<ADabdabaCharacter>& Other) { return !Other.IsValid() || Other.Get() == Member; });
	if (UDabdabaCrimeComponent* Component = UDabdabaCrimeComponent::Get(Member))
	{
		Component->SetHeistView(FDabdabaHeistView());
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

void UDabdabaHeistSubsystem::TickHeists()
{
	TArray<int32> Running;
	TArray<TWeakObjectPtr<ADabdabaCharacter>> Out;
	for (const FCrew& Crew : Crews)
	{
		if (!Crew.bRunning)
		{
			continue;
		}
		Running.Add(Crew.Serial);
		for (const TWeakObjectPtr<ADabdabaCharacter>& Member : Crew.Members)
		{
			const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Member.Get());
			if (Member.IsValid() && (Member->IsDowned() || (Arrest && (Arrest->IsCuffed() || Arrest->IsJailed()))))
			{
				Out.Add(Member);
			}
		}
	}
	for (const TWeakObjectPtr<ADabdabaCharacter>& Member : Out)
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

void UDabdabaHeistSubsystem::TickCrew(FCrew& Crew, double DeltaS)
{
	const FString Stage = StageOf(Crew);
	const ADabdabaHeistStageTrigger* Trigger = FindTrigger(Crew.HeistId, Stage);
	if (!Trigger)
	{
		UE_LOG(LogDabdabaLaw, Error, TEXT("Heist %s has no stage trigger '%s' in the level (docs/manual/WS-F.md)"), *Crew.HeistId.ToString(), *Stage);
		Finish(Crew, false, LOCTEXT("NoPlace", "The job fell through."));
		return;
	}
	int32 Present = 0;
	bool bEveryoneArmed = true;
	for (const TWeakObjectPtr<ADabdabaCharacter>& Member : Crew.Members)
	{
		Present += Trigger->Contains(Member.Get()) ? 1 : 0;
		const UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(Member.Get());
		bEveryoneArmed &= Combat && Combat->GetAvailableWeapons().Num() > 0;
	}
	const bool bAllHere = Present == Crew.Members.Num();
	if (Stage == TEXT("getaway"))
	{
		if (NowS() - Crew.StageStartedS > FDabdabaTuning::Get(this, TEXT("heist.getaway_timeout_s")))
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

void UDabdabaHeistSubsystem::Advance(FCrew& Crew)
{
	const bool bWasAlerted = Crew.Run.bPoliceAlerted;
	const dabdaba::rules::EHeistAdvance Result = dabdaba::rules::AdvanceHeist(Crew.Run, Crew.Rules, dabdaba::rules::CurrentHeistStage(Crew.Rules, Crew.Run));
	Crew.StageHeldS = 0.0;
	Crew.StageStartedS = NowS();
	if (Result == dabdaba::rules::EHeistAdvance::Completed)
	{
		Finish(Crew, true, LOCTEXT("Success", "You made it. Split the money and stay quiet."));
		return;
	}
	const bool bAlarm = Crew.Run.bPoliceAlerted && !bWasAlerted;
	const FName HeistId = Crew.HeistId;
	const FString Stage = StageOf(Crew);
	const TArray<TWeakObjectPtr<ADabdabaCharacter>> Members = Crew.Members;
	Publish(Crew, bAlarm ? LOCTEXT("Alert", "The alarm is ringing. Police are on the way.") : LOCTEXT("Next", "Next stage."));
	OnStageStarted.Broadcast(HeistId, Stage);
	// Last, on a copy of the crew: crime listeners may change the crew list.
	UDabdabaLawSubsystem* Law = bAlarm ? GetWorld()->GetSubsystem<UDabdabaLawSubsystem>() : nullptr;
	for (const TWeakObjectPtr<ADabdabaCharacter>& Member : Members)
	{
		if (Law && Member.IsValid())
		{
			Law->ReportCrime(Member.Get(), TEXT("heist"), Member->GetActorLocation());
		}
	}
}

void UDabdabaHeistSubsystem::Finish(FCrew& Crew, bool bSuccess, const FText& Message)
{
	const FCrew Done = Crew;
	Crews.RemoveAll([&Done](const FCrew& Other) { return Other.Serial == Done.Serial; });
	FDabdabaHeistView View;
	View.HeistId = Done.HeistId;
	View.Message = Message;
	for (const TWeakObjectPtr<ADabdabaCharacter>& Member : Done.Members)
	{
		if (UDabdabaCrimeComponent* Component = UDabdabaCrimeComponent::Get(Member.Get()))
		{
			Component->SetHeistView(View);
		}
	}
	if (bSuccess)
	{
		LastCompletedUnix.Add(Done.HeistId, DabdabaGameplay::NowUnix(this));
		RequestPayout(Done);
	}
	if (Done.bRunning)
	{
		OnHeistFinished.Broadcast(Done.HeistId, bSuccess);
	}
}

void UDabdabaHeistSubsystem::RequestPayout(const FCrew& Crew)
{
	TArray<TSharedPtr<FJsonValue>> Ids;
	TMap<FString, TWeakObjectPtr<ADabdabaCharacter>> ById;
	for (const TWeakObjectPtr<ADabdabaCharacter>& Member : Crew.Members)
	{
		const FString Id = DabdabaGameplay::GetCharacterId(Member.Get());
		if (!Id.IsEmpty())
		{
			Ids.Add(MakeShared<FJsonValueString>(Id));
			ById.Add(Id, Member);
		}
	}
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(FString());
	Payload->RemoveField(TEXT("character_id"));
	Payload->SetArrayField(TEXT("character_ids"), Ids);
	Payload->SetStringField(TEXT("heist_id"), Crew.HeistId.ToString());
	Payload->SetStringField(TEXT("stage_completed"), UTF8_TO_TCHAR(Crew.Rules.Stages.back().c_str()));
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_robbery_payout"), Payload, FDabdabaRpcComplete::CreateLambda([ById](const FDabdabaRpcResult& Result)
	{
		const FText Title = LOCTEXT("HeistTitle", "The job");
		const TArray<TSharedPtr<FJsonValue>>* Shares = nullptr;
		if (!Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetArrayField(TEXT("shares"), Shares) || !Shares)
		{
			UE_LOG(LogDabdabaLaw, Warning, TEXT("Heist payout refused: %s"), *Result.Reason);
			for (const TPair<FString, TWeakObjectPtr<ADabdabaCharacter>>& Pair : ById)
			{
				DabdabaGameplay::Notify(Pair.Value.Get(), TEXT("Messages"), Title, LOCTEXT("NoBuyer", "The buyer did not pay. The loot was worthless."));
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
				DabdabaGameplay::Notify(ById.FindRef(Id).Get(), TEXT("Messages"), Title,
					FText::Format(LOCTEXT("Share", "Your share is ₹{0}."), FText::AsNumber(FMath::RoundToInt64(Amount))));
			}
		}
	}));
}

void UDabdabaHeistSubsystem::Publish(const FCrew& Crew, const FText& Message) const
{
	FDabdabaHeistView View;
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
	for (const TWeakObjectPtr<ADabdabaCharacter>& Member : Crew.Members)
	{
		const ADabdabaPlayerState* State = DabdabaGameplay::GetDabdabaPlayerState(Member.Get());
		View.CrewNames.Add(State ? State->GetPublicName() : FText::GetEmpty());
	}
	for (const TWeakObjectPtr<ADabdabaCharacter>& Member : Crew.Members)
	{
		if (UDabdabaCrimeComponent* Component = UDabdabaCrimeComponent::Get(Member.Get()))
		{
			View.bIsLeader = Member == Crew.Leader;
			Component->SetHeistView(View);
		}
	}
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaHeistStatusCommand(
	TEXT("Dabdaba.Heist.Status"),
	TEXT("Dabdaba.Heist.Status [HeistId]: whether a heist is running and the on-duty police it needs (server)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UDabdabaHeistSubsystem* Heists = World ? World->GetSubsystem<UDabdabaHeistSubsystem>() : nullptr;
		const UDabdabaLawSubsystem* Law = World ? World->GetSubsystem<UDabdabaLawSubsystem>() : nullptr;
		const FName HeistId(Args.Num() > 0 ? *Args[0] : TEXT("heist_jeweller"));
		const FDabdabaHeistRow* Row = DabdabaLaw::FindHeist(World, HeistId);
		if (Heists && Law && Row)
		{
			UE_LOG(LogDabdabaLaw, Display, TEXT("%s: running %d, police %d/%d"), *HeistId.ToString(), Heists->IsHeistRunning(HeistId) ? 1 : 0, Law->GetOnDutyPoliceCount(), Row->MinPoliceOnline);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
