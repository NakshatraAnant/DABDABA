// Copyright [Working title]. All rights reserved.

#include "History/BharatHistoryGameMode.h"

#include "AIController.h"
#include "Backend/BharatBackendTypes.h"
#include "Backend/BharatServerBackendSubsystem.h"
#include "Character/BharatCharacter.h"
#include "Combat/BharatCombatComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "History/BharatHistoryDetectionVan.h"
#include "History/BharatHistoryGameState.h"
#include "History/BharatHistoryMissionDefinition.h"
#include "History/BharatHistoryMissionPoint.h"
#include "History/BharatHistoryPlayerComponent.h"
#include "History/BharatHistoryPoliceCheck.h"
#include "History/BharatHistoryRulesBridge.h"
#include "History/BharatHistorySubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "BharatHistory"

namespace HistRules = bharat::rules::history;

namespace BharatHistoryGameModePrivate
{
	/** The packed transmitter as a carried item (a key of Mechanics.ContrabandItems and ConcealmentItems). */
	const FName TrunkItem(TEXT("transmitter_trunk"));
	const FName TransmitterTarget(TEXT("transmitter"));
	const FName FailOptional(TEXT("fail_optional"));
	const FName EscortLost(TEXT("escort_lost"));

	constexpr float TickSeconds = 0.1f;
	/** Friends get this long to load in and pick a side; the mission starts sooner when everyone is ready. */
	constexpr float LobbySeconds = 30.f;
	/** Time for "What really happened" and the quiz before everyone is taken back. */
	constexpr float DebriefSeconds = 300.f;
	/** A defended point is lost after nobody has stood there for this long. */
	constexpr float DefendLostSeconds = 15.f;
	/** Long enough to reconnect after a dropped mobile connection. */
	constexpr float EmptyExitSeconds = 120.f;
	constexpr float NeverJoinedExitSeconds = 600.f;
	constexpr int32 MaxCompleteAttempts = 4;
	constexpr int32 BearingsPerVan = 3;
	constexpr int32 MaxTicketLength = 128;

	std::string ToStd(FName Name)
	{
		return std::string(TCHAR_TO_UTF8(*Name.ToString()));
	}

	/** The deployment's environment first, then a command-line switch, then the map URL. */
	FString ReadSetting(const FString& Options, const TCHAR* Option, const TCHAR* Switch, const TCHAR* Variable)
	{
		FString Value = FPlatformMisc::GetEnvironmentVariable(Variable);
		if (Value.IsEmpty())
		{
			FParse::Value(FCommandLine::Get(), Switch, Value);
		}
		return Value.IsEmpty() ? UGameplayStatics::ParseOption(Options, Option) : Value;
	}
}

namespace HistMode = BharatHistoryGameModePrivate;

ABharatHistoryGameMode::ABharatHistoryGameMode()
{
	GameStateClass = ABharatHistoryGameState::StaticClass();
	PlayerControllerClass = ABharatPlayerController::StaticClass();
	PlayerStateClass = ABharatPlayerState::StaticClass();
	DefaultPawnClass = ABharatCharacter::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = HistMode::TickSeconds;
}

// ---- Setup ---------------------------------------------------------------------------------------------------------

void ABharatHistoryGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	const FName MissionId(*HistMode::ReadSetting(Options, TEXT("mission"), TEXT("HistoryMission="), TEXT("BHARAT_HISTORY_MISSION_ID")));
	SessionId = HistMode::ReadSetting(Options, TEXT("session"), TEXT("HistorySession="), TEXT("BHARAT_HISTORY_SESSION_ID"));

	UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this);
	UBharatHistoryMissionDefinition* Definition = History ? History->GetMission(MissionId) : nullptr;
	if (!Definition || !Definition->bFullyAuthored || History->GetRuleProblems(MissionId).Num() > 0)
	{
		// A mission the rules reject must never run, whoever asked for it. Without a mission every join is refused.
		ErrorMessage = FString::Printf(TEXT("History mission '%s' cannot run"), *MissionId.ToString());
		UE_LOG(LogBharatHistory, Error, TEXT("%s"), *ErrorMessage);
		return;
	}
	Mission = Definition;
	History->SetActiveMission(Definition);

	std::vector<HistRules::FObjectiveNode> Nodes;
	for (const FBharatHistoryObjective& Objective : Mission->Objectives)
	{
		HistRules::FObjectiveNode Node;
		Node.Id = HistMode::ToStd(Objective.Id);
		for (const FName& Required : Objective.Requires)
		{
			Node.Requires.push_back(HistMode::ToStd(Required));
		}
		Node.bFinal = Objective.bFinal;
		Node.bOptional = Objective.bOptional;
		Nodes.push_back(Node);
	}
	Graph = HistRules::FObjectiveGraph(Nodes);
	RadioConfig = BharatHistoryBridge::ToRadioConfig(Mission->Mechanics);
	VanConfig = BharatHistoryBridge::ToDirectionFindingConfig(Mission->Mechanics);
	StealthConfig = BharatHistoryBridge::ToStealthConfig(Mission->Mechanics);
	for (const FBharatHistoryFailState& Fail : Mission->FailStates)
	{
		FailLines.Add(Fail.Line);
	}
	Random.GenerateNewSeed();
}

void ABharatHistoryGameMode::InitGameState()
{
	Super::InitGameState();
	ABharatHistoryGameState* State = GetHistoryState();
	if (State && Mission)
	{
		State->SetMissionId(Mission->MissionId);
	}
}

void ABharatHistoryGameMode::StartPlay()
{
	Super::StartPlay();
	if (!Mission)
	{
		return;
	}
	UWorld* World = GetWorld();
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		ProtectActor(*It);
	}
	ActorSpawnedHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateWeakLambda(this, [this](AActor* Actor)
	{
		ProtectActor(Actor);
	}));

	Transmitter = ABharatHistoryTransmitter::Find(World);
	if (Transmitter)
	{
		Transmitter->Configure(RadioConfig, Random.RandHelper(MAX_int32));
	}
	for (TActorIterator<ABharatHistoryDetectionVan> It(World); It && Vans.Num() < VanConfig.VanCount; ++It)
	{
		Vans.Add(*It);
	}
	for (TActorIterator<ABharatHistoryPoliceCheck> It(World); It; ++It)
	{
		Checks.Add(*It);
	}

	// Report level mistakes at start instead of leaving players stuck at an objective half an hour in.
	for (const FBharatHistoryObjective& Objective : Mission->Objectives)
	{
		const bool bNeedsPoint = Objective.TargetKind == EBharatHistoryTargetKind::Location || Objective.Kind == EBharatHistoryObjectiveKind::Speak;
		if (bNeedsPoint && !Objective.bFinal && !ABharatHistoryMissionPoint::Find(World, Objective.Target))
		{
			UE_LOG(LogBharatHistory, Error, TEXT("The level has no mission point '%s' for objective %s"), *Objective.Target.ToString(), *Objective.Id.ToString());
		}
	}
	PublishObjectives();
}

void ABharatHistoryGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
	}
	if (UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this))
	{
		History->SetActiveMission(nullptr);
	}
	Super::EndPlay(EndPlayReason);
}

ABharatHistoryGameState* ABharatHistoryGameMode::GetHistoryState() const
{
	return GetGameState<ABharatHistoryGameState>();
}

TArray<UBharatHistoryPlayerComponent*> ABharatHistoryGameMode::GetPlayers() const
{
	TArray<UBharatHistoryPlayerComponent*> Result;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (UBharatHistoryPlayerComponent* Player = FindPlayer(It->Get()))
		{
			Result.Add(Player);
		}
	}
	return Result;
}

UBharatHistoryPlayerComponent* ABharatHistoryGameMode::FindPlayer(const AController* Controller) const
{
	return Controller ? Controller->FindComponentByClass<UBharatHistoryPlayerComponent>() : nullptr;
}

UBharatHistoryPlayerComponent* ABharatHistoryGameMode::FindTrunkCarrier() const
{
	for (UBharatHistoryPlayerComponent* Player : GetPlayers())
	{
		if (Player->HasItem(HistMode::TrunkItem))
		{
			return Player;
		}
	}
	return nullptr;
}

// ---- Sensitivity rules at run time ---------------------------------------------------------------------------------

void ABharatHistoryGameMode::ProtectActor(AActor* Actor) const
{
	if (!Actor || !Mission)
	{
		return;
	}
	// A second line of defence behind UBharatHistorySubsystem::IsDamageAllowed, which Combat asks first.
	const bool bProtected = HistRules::IsAlwaysProtected(BharatHistoryBridge::RoleOf(Actor));
	if (bProtected || (Actor->IsA<APawn>() && !Mission->AllowsPlayerViolence()))
	{
		Actor->SetCanBeDamaged(false);
	}
}

void ABharatHistoryGameMode::GiveLoadout(UBharatHistoryPlayerComponent& Player, FName SideId)
{
	const FBharatHistoryLoadout* Loadout = Mission->FindLoadout(SideId);
	const bool bWeapons = Loadout && Loadout->Weapons.Num() > 0 && Mission->AllowsPlayerViolence();
	Player.SetSide(SideId, Loadout ? Loadout->Clothing : TArray<FName>(), bWeapons);
	Player.SetCarriedItems(Loadout ? Loadout->Items : TArray<FName>());
	ApplyWeapons(Player);
}

void ABharatHistoryGameMode::ApplyWeapons(const UBharatHistoryPlayerComponent& Player) const
{
	const APawn* Pawn = Player.GetPawn();
	UBharatCombatComponent* Combat = Pawn ? Pawn->FindComponentByClass<UBharatCombatComponent>() : nullptr;
	if (!Combat)
	{
		return;
	}
	// Replaces what the character owns in the city for this session only: nothing modern enters the period.
	const FBharatHistoryLoadout* Loadout = Player.AreWeaponsEnabled() ? Mission->FindLoadout(Player.GetSideId()) : nullptr;
	Combat->Holster();
	Combat->SetInventory(Loadout ? Loadout->Weapons : TArray<FName>(), TMap<FName, int32>(), false);
	// An empty inventory still leaves fists; restrained characters cannot hit, draw or fire at all.
	Combat->SetRestrained(!Player.AreWeaponsEnabled());
}

// ---- Joining and leaving -------------------------------------------------------------------------------------------

void ABharatHistoryGameMode::PreLoginAsync(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, const FOnPreLoginCompleteDelegate& OnComplete)
{
	FString Error;
	PreLogin(Options, Address, UniqueId, Error);
	const FString Ticket = UGameplayStatics::ParseOption(Options, TEXT("ticket"));
	if (Error.IsEmpty() && (!Mission || Ticket.IsEmpty() || Ticket.Len() > HistMode::MaxTicketLength))
	{
		Error = TEXT("This flashback needs an invitation.");
	}
	UBharatServerBackendSubsystem* Backend = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;
	if (Error.IsEmpty() && !Backend)
	{
		Error = TEXT("The flashback is not available.");
	}
	if (!Error.IsEmpty())
	{
		OnComplete.ExecuteIfBound(Error);
		return;
	}

	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("ticket"), Ticket);
	Backend->CallServerRpc(TEXT("srv_history_session_ticket"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, Ticket, OnComplete](const FBharatRpcResult& Result)
	{
		FBharatHistoryTicketInfo Info;
		const bool bValid = Result.bOk && FBharatHistoryTicketInfo::FromJson(Result.Payload, Info) && Info.MissionId == Mission->MissionId;
		// A fixed local server has no session id of its own and takes it from the first valid ticket.
		if (bValid && SessionId.IsEmpty())
		{
			SessionId = Info.SessionId;
		}
		if (!bValid || Info.SessionId != SessionId)
		{
			// The ticket itself is never logged.
			UE_LOG(LogBharatHistory, Warning, TEXT("Refused a join: %s"), Result.bOk ? TEXT("the ticket is for another session") : *Result.Reason);
			OnComplete.ExecuteIfBound(TEXT("This invitation is not valid any more."));
			return;
		}
		ValidTickets.Add(Ticket, Info);
		OnComplete.ExecuteIfBound(FString());
	}));
}

FString ABharatHistoryGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString Error = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	if (!Error.IsEmpty())
	{
		return Error;
	}
	const FBharatHistoryTicketInfo* Info = ValidTickets.Find(UGameplayStatics::ParseOption(Options, TEXT("ticket")));
	// Only a standalone playtest (one machine, no network) may run without a ticket, and it earns nothing.
	if (!Mission || (!Info && GetNetMode() != NM_Standalone))
	{
		return TEXT("This flashback needs an invitation.");
	}

	int32 Others = 0;
	for (UBharatHistoryPlayerComponent* Player : GetPlayers())
	{
		if (Info && Player->UserId == Info->UserId)
		{
			// The same player reconnected before the old connection timed out.
			if (GameSession)
			{
				GameSession->KickPlayer(Player->GetController(), LOCTEXT("JoinedAgain", "You joined from another connection."));
			}
			continue;
		}
		++Others;
	}
	if (Others >= Mission->MaxPlayers)
	{
		return TEXT("This flashback is full.");
	}

	UBharatHistoryPlayerComponent* Player = NewObject<UBharatHistoryPlayerComponent>(NewPlayerController, TEXT("BharatHistoryPlayer"));
	Player->UserId = Info ? Info->UserId : FString();
	Player->RegisterComponent();
	GiveLoadout(*Player, Mission->GetFirstPlayableSide());
	for (const FName& Item : OrphanItems)
	{
		Player->AddItem(Item);
	}
	OrphanItems.Reset();
	bHadPlayers = true;
	return FString();
}

void ABharatHistoryGameMode::Logout(AController* Exiting)
{
	UBharatHistoryPlayerComponent* Leaving = FindPlayer(Exiting);
	if (Leaving && Mission)
	{
		if (Operator == Leaving && Transmitter)
		{
			Transmitter->SetOnAir(false);
			Operator.Reset();
		}
		// Mission items stay with the group, so a lost connection never makes the mission impossible to finish.
		UBharatHistoryPlayerComponent* Heir = nullptr;
		for (UBharatHistoryPlayerComponent* Other : GetPlayers())
		{
			if (Other != Leaving)
			{
				Heir = Other;
				break;
			}
		}
		for (const FName& Item : Leaving->GetCarriedItems())
		{
			if (!Mission->Mechanics.ContrabandItems.Contains(Item))
			{
				continue;
			}
			if (Heir)
			{
				Heir->AddItem(Item);
			}
			else
			{
				OrphanItems.Add(Item);
			}
		}
	}
	Super::Logout(Exiting);
}

AActor* ABharatHistoryGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (ABharatHistoryMissionPoint* Point = ABharatHistoryMissionPoint::Find(GetWorld(), Checkpoint.SpawnPoint))
	{
		return Point;
	}
	for (TActorIterator<ABharatHistoryMissionPoint> It(GetWorld()); It; ++It)
	{
		if (It->Kind == EBharatHistoryPointKind::Spawn)
		{
			return *It;
		}
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

void ABharatHistoryGameMode::FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation)
{
	Super::FinishRestartPlayer(NewPlayer, StartRotation);
	const UBharatHistoryPlayerComponent* Player = FindPlayer(NewPlayer);
	if (Player && Mission)
	{
		ProtectActor(Player->GetPawn());
		ApplyWeapons(*Player);
	}
}

// ---- Phases --------------------------------------------------------------------------------------------------------

void ABharatHistoryGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickShutdown(DeltaSeconds);
	const ABharatHistoryGameState* State = GetHistoryState();
	if (!Mission || !State)
	{
		return;
	}
	PhaseSeconds += DeltaSeconds;
	switch (State->GetPhase())
	{
	case EBharatHistoryPhase::WaitingForPlayers:
		TickLobby();
		break;
	case EBharatHistoryPhase::InProgress:
		TickObjectives(DeltaSeconds);
		TickBroadcast(DeltaSeconds);
		TickPolice(DeltaSeconds);
		TickVans(DeltaSeconds);
		break;
	case EBharatHistoryPhase::Ending:
		TickObjectives(DeltaSeconds);
		break;
	case EBharatHistoryPhase::Debrief:
		TickDebrief();
		break;
	case EBharatHistoryPhase::Returning:
		// Players are on their way back; TickShutdown ends the empty server.
		break;
	}
}

void ABharatHistoryGameMode::TickLobby()
{
	const TArray<UBharatHistoryPlayerComponent*> Players = GetPlayers();
	if (Players.Num() == 0)
	{
		PhaseSeconds = 0.f;
		return;
	}
	const bool bWaiting = Players.ContainsByPredicate([](const UBharatHistoryPlayerComponent* Player) { return !Player->bReady; });
	if (!bWaiting || PhaseSeconds >= HistMode::LobbySeconds)
	{
		StartMission();
	}
}

void ABharatHistoryGameMode::TickShutdown(float DeltaSeconds)
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		return;
	}
	EmptyServerSeconds = GetNumPlayers() > 0 ? 0.f : EmptyServerSeconds + DeltaSeconds;
	if (EmptyServerSeconds >= (bHadPlayers ? HistMode::EmptyExitSeconds : HistMode::NeverJoinedExitSeconds))
	{
		// Session servers cost money for every minute they run, so an empty one ends itself.
		UE_LOG(LogBharatHistory, Log, TEXT("The history session is empty: shutting down"));
		EmptyServerSeconds = 0.f;
		FPlatformMisc::RequestExit(false);
	}
}

void ABharatHistoryGameMode::StartMission()
{
	PhaseSeconds = 0.f;
	GetHistoryState()->SetPhase(EBharatHistoryPhase::InProgress);
	SaveCheckpoint(NAME_None, NAME_None);
	ActivateNewObjectives();
}

// ---- Objectives ----------------------------------------------------------------------------------------------------

bool ABharatHistoryGameMode::IsObjectiveActive(const FBharatHistoryObjective& Objective) const
{
	return Graph.GetState(HistMode::ToStd(Objective.Id)) == HistRules::EObjectiveState::Active && !FailedOptional.Contains(Objective.Id);
}

TArray<FName> ABharatHistoryGameMode::GetActiveObjectives() const
{
	TArray<FName> Result;
	if (Mission)
	{
		for (const FBharatHistoryObjective& Objective : Mission->Objectives)
		{
			if (IsObjectiveActive(Objective))
			{
				Result.Add(Objective.Id);
			}
		}
	}
	return Result;
}

void ABharatHistoryGameMode::TickObjectives(float DeltaSeconds)
{
	for (const FBharatHistoryObjective& Objective : Mission->Objectives)
	{
		if (!IsObjectiveActive(Objective))
		{
			continue;
		}
		switch (Objective.Kind)
		{
		case EBharatHistoryObjectiveKind::Reach:
		case EBharatHistoryObjectiveKind::StealthAvoid:
		case EBharatHistoryObjectiveKind::Witness:
		case EBharatHistoryObjectiveKind::Defend:
		case EBharatHistoryObjectiveKind::Capture:
			TickPresence(Objective, DeltaSeconds);
			break;
		case EBharatHistoryObjectiveKind::Escort:
			TickEscort(Objective);
			break;
		default:
			// Speak, gather, interact, broadcast and defeat advance on their own events.
			break;
		}
	}
}

void ABharatHistoryGameMode::TickPresence(const FBharatHistoryObjective& Objective, float DeltaSeconds)
{
	const ABharatHistoryMissionPoint* Point = ABharatHistoryMissionPoint::Find(GetWorld(), Objective.Target);
	if (!Point)
	{
		return;
	}
	const TArray<UBharatHistoryPlayerComponent*> Players = GetPlayers();
	const auto IsInside = [Point](const UBharatHistoryPlayerComponent* Player)
	{
		const APawn* Pawn = Player->GetPawn();
		return Pawn && Point->Contains(Pawn->GetActorLocation());
	};
	bool bInside = Players.ContainsByPredicate(IsInside);

	if (Objective.Kind == EBharatHistoryObjectiveKind::StealthAvoid)
	{
		// What has to stay hidden must arrive, not just a friend who carries nothing.
		const bool bCarrierOutside = Players.ContainsByPredicate([this, &IsInside](const UBharatHistoryPlayerComponent* Player)
		{
			return Player->CountContraband(Mission->Mechanics) > 0 && !IsInside(Player);
		});
		bInside = bInside && !bCarrierOutside;
		if (bInside && Transmitter && Transmitter->IsPacked())
		{
			if (UBharatHistoryPlayerComponent* Carrier = FindTrunkCarrier())
			{
				Carrier->RemoveItem(HistMode::TrunkItem);
				Transmitter->Unpack(Point->GetActorTransform());
			}
		}
	}
	else if (Objective.Kind == EBharatHistoryObjectiveKind::Capture && bInside)
	{
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(BharatHistoryTags::Enemy) && Point->Contains(It->GetActorLocation()))
			{
				return;
			}
		}
	}

	const float HeldSeconds = Held.FindRef(Objective.Id);
	if (bInside)
	{
		Abandoned.Remove(Objective.Id);
		Held.Add(Objective.Id, HeldSeconds + DeltaSeconds);
		if (HeldSeconds + DeltaSeconds >= Objective.DurationSeconds)
		{
			CompleteObjective(Objective.Id);
		}
	}
	else if (Objective.Kind == EBharatHistoryObjectiveKind::Defend && HeldSeconds > 0.f)
	{
		const float EmptyFor = Abandoned.FindRef(Objective.Id) + DeltaSeconds;
		Abandoned.Add(Objective.Id, EmptyFor);
		if (EmptyFor >= HistMode::DefendLostSeconds)
		{
			TriggerFail(TEXT("defend_point_lost"));
		}
	}
}

APawn* ABharatHistoryGameMode::FindEscorted(FName ObjectiveId) const
{
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(BharatHistoryTags::Escort) && It->ActorHasTag(ObjectiveId))
		{
			return *It;
		}
	}
	return nullptr;
}

void ABharatHistoryGameMode::TickEscort(const FBharatHistoryObjective& Objective)
{
	APawn* Escorted = FindEscorted(Objective.Id);
	if (!Escorted)
	{
		TriggerFail(HistMode::EscortLost);
		return;
	}
	const ABharatHistoryMissionPoint* Point = ABharatHistoryMissionPoint::Find(GetWorld(), Objective.Target);
	if (Point && Point->Contains(Escorted->GetActorLocation()))
	{
		CompleteObjective(Objective.Id);
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextEscortMove)
	{
		return;
	}
	NextEscortMove = Now + 1.0;
	APawn* Nearest = nullptr;
	double Best = TNumericLimits<double>::Max();
	for (const UBharatHistoryPlayerComponent* Player : GetPlayers())
	{
		APawn* Pawn = Player->GetPawn();
		const double DistanceSq = Pawn ? FVector::DistSquared(Pawn->GetActorLocation(), Escorted->GetActorLocation()) : Best;
		if (DistanceSq < Best)
		{
			Best = DistanceSq;
			Nearest = Pawn;
		}
	}
	AAIController* Controller = Cast<AAIController>(Escorted->GetController());
	if (Controller && Nearest)
	{
		Controller->MoveToActor(Nearest, 200.f);
	}
}

void ABharatHistoryGameMode::AddObjectiveProgress(FName ObjectiveId, int32 Amount)
{
	const FBharatHistoryObjective* Objective = Mission ? Mission->FindObjective(ObjectiveId) : nullptr;
	if (!Objective || Amount <= 0 || !IsObjectiveActive(*Objective))
	{
		return;
	}
	const int32 Remaining = FMath::Max(0, Objective->Count - Progress.FindRef(ObjectiveId));
	if (Amount >= Remaining)
	{
		CompleteObjective(ObjectiveId);
		return;
	}
	Progress.FindOrAdd(ObjectiveId) += Amount;
	PublishObjectives();
}

void ABharatHistoryGameMode::CompleteObjective(FName ObjectiveId)
{
	const FBharatHistoryObjective* Objective = Mission->FindObjective(ObjectiveId);
	if (!Objective || !Graph.Complete(HistMode::ToStd(ObjectiveId)))
	{
		return;
	}
	Progress.Add(ObjectiveId, Objective->Count);
	if (Objective->Kind == EBharatHistoryObjectiveKind::Broadcast && Transmitter)
	{
		Transmitter->SetOnAir(false);
		Operator.Reset();
	}
	UE_LOG(LogBharatHistory, Log, TEXT("Objective complete: %s"), *ObjectiveId.ToString());
	if (const FBharatHistoryCheckpoint* Reached = Mission->FindCheckpointAfter(ObjectiveId))
	{
		++CheckpointCount;
		SaveCheckpoint(Reached->Id, Reached->SpawnPoint);
	}
	if (Graph.IsMissionComplete())
	{
		PublishObjectives();
		PhaseSeconds = 0.f;
		GetHistoryState()->SetPhase(EBharatHistoryPhase::Debrief);
		return;
	}
	ActivateNewObjectives();
}

void ABharatHistoryGameMode::ActivateNewObjectives()
{
	bool bFinalActive = false;
	for (const FBharatHistoryObjective& Objective : Mission->Objectives)
	{
		if (!IsObjectiveActive(Objective))
		{
			continue;
		}
		bFinalActive |= Objective.bFinal;
		if (!ActivatedAt.Contains(Objective.Id))
		{
			ActivatedAt.Add(Objective.Id, GetWorld()->GetTimeSeconds());
		}
		// Lines play once, not again after every restart. Fail lines wait for their failure.
		if (!Announced.Contains(Objective.Id))
		{
			Announced.Add(Objective.Id);
			for (const FBharatHistoryDialogueLine& Line : Mission->GetDialogueForObjective(Objective.Id))
			{
				if (!FailLines.Contains(Line.Id))
				{
					PlayLine(Line.Id);
				}
			}
		}
	}
	PublishObjectives();
	if (bFinalActive && GetHistoryState()->GetPhase() == EBharatHistoryPhase::InProgress)
	{
		// Every mission ends at the real place as it is now (docs/05).
		PhaseSeconds = 0.f;
		GetHistoryState()->SetPhase(EBharatHistoryPhase::Ending);
	}
}

void ABharatHistoryGameMode::PublishObjectives()
{
	ABharatHistoryGameState* State = GetHistoryState();
	if (!State)
	{
		return;
	}
	TArray<FBharatHistoryObjectiveStatus> Statuses;
	for (const FBharatHistoryObjective& Objective : Mission->Objectives)
	{
		FBharatHistoryObjectiveStatus Status;
		Status.Id = Objective.Id;
		Status.Target = Objective.Count;
		Status.Progress = Progress.FindRef(Objective.Id);
		if (Graph.GetState(HistMode::ToStd(Objective.Id)) == HistRules::EObjectiveState::Complete)
		{
			Status.State = EBharatHistoryObjectiveState::Complete;
		}
		else if (IsObjectiveActive(Objective))
		{
			Status.State = EBharatHistoryObjectiveState::Active;
		}
		Statuses.Add(Status);
	}
	State->SetObjectives(Statuses);
}

// ---- Requests ------------------------------------------------------------------------------------------------------

bool ABharatHistoryGameMode::IsInReach(const UBharatHistoryPlayerComponent& Player, const AActor& Target) const
{
	const APawn* Pawn = Player.GetPawn();
	return Pawn && FVector::DistSquared(Pawn->GetActorLocation(), Target.GetActorLocation()) <= FMath::Square(Mission->Mechanics.InteractRangeM * 100.f);
}

void ABharatHistoryGameMode::HandleInteract(UBharatHistoryPlayerComponent& Player, AActor& Target)
{
	const ABharatHistoryGameState* State = GetHistoryState();
	if (!Mission || !State || State->GetPhase() != EBharatHistoryPhase::InProgress || !IsInReach(Player, Target))
	{
		return;
	}
	ABharatHistoryMissionPoint* Point = Cast<ABharatHistoryMissionPoint>(&Target);
	const bool bRadio = Transmitter && &Target == Transmitter.Get() && !Transmitter->IsPacked();
	if (!Point && !bRadio)
	{
		return;
	}
	if (Point && Point->Kind == EBharatHistoryPointKind::Container)
	{
		if (!Player.HasItem(Point->ItemId) && Mission->Mechanics.ConcealmentItems.Contains(Point->ItemId))
		{
			Player.AddItem(Point->ItemId);
		}
		return;
	}

	for (const FBharatHistoryObjective& Objective : Mission->Objectives)
	{
		if (!IsObjectiveActive(Objective))
		{
			continue;
		}
		if (Point && Objective.Kind == EBharatHistoryObjectiveKind::Gather && Point->Kind == EBharatHistoryPointKind::GatherItem
			&& Point->ItemId == Objective.Target && !Point->IsConsumed())
		{
			Point->SetConsumed(true);
			Player.AddItem(Point->ItemId);
			AddObjectiveProgress(Objective.Id);
			return;
		}
		if (Point && Point->PointId == Objective.Target
			&& (Objective.Kind == EBharatHistoryObjectiveKind::Speak || Objective.Kind == EBharatHistoryObjectiveKind::Interact))
		{
			AddObjectiveProgress(Objective.Id);
			return;
		}
		if (bRadio && Objective.Kind == EBharatHistoryObjectiveKind::Interact && Objective.Target == HistMode::TransmitterTarget)
		{
			if (Transmitter->IsAssembled())
			{
				Transmitter->Pack();
				Operator.Reset();
				Player.AddItem(HistMode::TrunkItem);
				AddObjectiveProgress(Objective.Id);
				return;
			}
			// The parts are whatever this mission has the players gather.
			for (const FBharatHistoryObjective& Gather : Mission->Objectives)
			{
				if (Gather.Kind == EBharatHistoryObjectiveKind::Gather && Player.HasItem(Gather.Target) && Transmitter->InstallPart(Gather.Target))
				{
					Player.RemoveItem(Gather.Target);
					AddObjectiveProgress(Objective.Id);
					return;
				}
			}
			Player.ClientNotice(LOCTEXT("NeedPart", "The set still needs a part that you are not carrying."));
			return;
		}
	}
}

void ABharatHistoryGameMode::HandleChooseSide(UBharatHistoryPlayerComponent& Player, FName SideId)
{
	const ABharatHistoryGameState* State = GetHistoryState();
	if (!Mission || !State || State->GetPhase() != EBharatHistoryPhase::WaitingForPlayers)
	{
		return;
	}
	const FBharatHistorySide* Side = Mission->Sides.FindByPredicate([SideId](const FBharatHistorySide& Candidate) { return Candidate.Id == SideId; });
	if (Side && Side->bPlayable)
	{
		GiveLoadout(Player, SideId);
	}
}

void ABharatHistoryGameMode::HandleEnemyDefeated(AActor* Enemy)
{
	if (!Mission || !Enemy || !Mission->AllowsPlayerViolence())
	{
		return;
	}
	const HistRules::EActorRole EnemyRole = BharatHistoryBridge::RoleOf(Enemy);
	if (EnemyRole != HistRules::EActorRole::EnemyCombatant && EnemyRole != HistRules::EActorRole::EnemyVessel)
	{
		return;
	}
	for (const FBharatHistoryObjective& Objective : Mission->Objectives)
	{
		if (Objective.Kind == EBharatHistoryObjectiveKind::Defeat && IsObjectiveActive(Objective) && Enemy->ActorHasTag(Objective.Target))
		{
			AddObjectiveProgress(Objective.Id);
			return;
		}
	}
}

// ---- Radio ---------------------------------------------------------------------------------------------------------

const FBharatHistoryObjective* ABharatHistoryGameMode::FindActiveBroadcast() const
{
	return Mission->Objectives.FindByPredicate([this](const FBharatHistoryObjective& Objective)
	{
		return Objective.Kind == EBharatHistoryObjectiveKind::Broadcast && IsObjectiveActive(Objective);
	});
}

void ABharatHistoryGameMode::HandleSetOnAir(UBharatHistoryPlayerComponent& Player, bool bOn)
{
	if (!Mission || !Transmitter || !IsInReach(Player, *Transmitter))
	{
		return;
	}
	if (!bOn)
	{
		if (Operator == &Player)
		{
			Transmitter->SetOnAir(false);
			Operator.Reset();
		}
		return;
	}
	const FBharatHistoryObjective* Broadcast = FindActiveBroadcast();
	if (!Broadcast || Operator.IsValid())
	{
		return;
	}
	if (Broadcast->ScheduleSlotSeconds > 0.f && Progress.FindRef(Broadcast->Id) == 0)
	{
		const double SinceActive = GetWorld()->GetTimeSeconds() - ActivatedAt.FindRef(Broadcast->Id);
		if (HistRules::CheckSchedule(RadioConfig, SinceActive, Broadcast->ScheduleSlotSeconds) == HistRules::EScheduleStatus::TooEarly)
		{
			Player.ClientNotice(LOCTEXT("TooEarly", "Not yet. Listeners tune in at the announced time."));
			return;
		}
	}
	if (Transmitter->SetOnAir(true))
	{
		Player.DialInput = 0.f;
		Operator = &Player;
	}
}

void ABharatHistoryGameMode::TickBroadcast(float DeltaSeconds)
{
	if (!Transmitter)
	{
		return;
	}
	if (Operator.IsValid() && !IsInReach(*Operator, *Transmitter))
	{
		Operator.Reset();
	}
	if (!Operator.IsValid() && Transmitter->IsOnAir())
	{
		Transmitter->SetOnAir(false);
	}
	const FBharatHistoryObjective* Broadcast = FindActiveBroadcast();
	if (!Broadcast)
	{
		return;
	}
	if (Transmitter->IsOnAir())
	{
		AddObjectiveProgress(Broadcast->Id, Transmitter->StepBroadcast(Operator->DialInput, DeltaSeconds));
	}
	else if (Broadcast->ScheduleSlotSeconds > 0.f && Progress.FindRef(Broadcast->Id) == 0)
	{
		const double SinceActive = GetWorld()->GetTimeSeconds() - ActivatedAt.FindRef(Broadcast->Id);
		if (HistRules::CheckSchedule(RadioConfig, SinceActive, Broadcast->ScheduleSlotSeconds) == HistRules::EScheduleStatus::Missed)
		{
			TriggerFail(TEXT("broadcast_slot_missed"));
		}
	}
}

// ---- Police checks and detection vans ------------------------------------------------------------------------------

void ABharatHistoryGameMode::TickPolice(float DeltaSeconds)
{
	if (Checks.Num() == 0)
	{
		return;
	}
	const FBharatHistoryMechanics& Mechanics = Mission->Mechanics;
	const bool bStealthActive = Mission->Objectives.ContainsByPredicate([this](const FBharatHistoryObjective& Objective)
	{
		return Objective.Kind == EBharatHistoryObjectiveKind::StealthAvoid && IsObjectiveActive(Objective);
	});

	for (UBharatHistoryPlayerComponent* Player : GetPlayers())
	{
		ABharatHistoryPoliceCheck::FSubject Subject;
		Subject.Pawn = Player->GetPawn();
		Subject.Contraband = Player->CountContraband(Mechanics);
		Subject.Concealment = Player->GetConcealment(Mechanics);
		if (!Subject.Pawn || (!bStealthActive && Subject.Contraband == 0))
		{
			Player->SetSuspicion(0.f);
			continue;
		}
		double Highest = 0.0;
		for (ABharatHistoryPoliceCheck* Check : Checks)
		{
			const HistRules::EStealthEvent Event = Check->Observe(StealthConfig, Subject, Mechanics.CrowdRadiusM, Mechanics.RunningSpeedMps, DeltaSeconds);
			Highest = FMath::Max(Highest, Check->GetSuspicion(Subject.Pawn));
			if (Event == HistRules::EStealthEvent::Questioned)
			{
				++Detections;
				Player->ClientNotice(LOCTEXT("Questioned", "A constable is watching you. Slow down and stay with the crowd."));
			}
			else if (Event == HistRules::EStealthEvent::Searched)
			{
				++Detections;
				if (HistRules::SearchFindsContraband(Subject.Contraband, Subject.Concealment, Random.FRand()))
				{
					TriggerFail(TEXT("searched_with_contraband"));
					return;
				}
				Player->ClientNotice(LOCTEXT("SearchedClear", "The constable searched you, found nothing and let you pass."));
			}
		}
		Player->SetSuspicion(static_cast<float>(Highest));
	}

	if (Mechanics.EscortContraband <= 0)
	{
		return;
	}
	for (const FBharatHistoryObjective& Objective : Mission->Objectives)
	{
		if (Objective.Kind != EBharatHistoryObjectiveKind::Escort || !IsObjectiveActive(Objective))
		{
			continue;
		}
		ABharatHistoryPoliceCheck::FSubject Subject;
		Subject.Pawn = FindEscorted(Objective.Id);
		Subject.Contraband = Mechanics.EscortContraband;
		Subject.Concealment = Mechanics.EscortConcealment;
		for (ABharatHistoryPoliceCheck* Check : Checks)
		{
			if (Check->Observe(StealthConfig, Subject, Mechanics.CrowdRadiusM, Mechanics.RunningSpeedMps, DeltaSeconds) == HistRules::EStealthEvent::Searched
				&& HistRules::SearchFindsContraband(Subject.Contraband, Subject.Concealment, Random.FRand()))
			{
				TriggerFail(TEXT("escort_searched_with_contraband"));
				return;
			}
		}
	}
}

void ABharatHistoryGameMode::TickVans(float DeltaSeconds)
{
	const bool bHunting = Transmitter && Vans.Num() > 0 && Mission->Mechanics.VansActiveDuring.ContainsByPredicate([this](const FName& Id)
	{
		const FBharatHistoryObjective* Objective = Mission->FindObjective(Id);
		return Objective && IsObjectiveActive(*Objective);
	});
	if (!bHunting)
	{
		Bearings.clear();
		LastFix = HistRules::FFixEstimate();
		return;
	}
	BearingTimer += DeltaSeconds;
	if (Transmitter->IsOnAir() && BearingTimer >= VanConfig.BearingIntervalSeconds)
	{
		BearingTimer = 0.0;
		const HistRules::FVec2 Station = BharatHistoryBridge::ToMetres2D(Transmitter->GetActorLocation());
		for (const ABharatHistoryDetectionVan* Van : Vans)
		{
			Bearings.push_back(HistRules::TakeBearing(VanConfig, BharatHistoryBridge::ToMetres2D(Van->GetActorLocation()), Station,
				Transmitter->GetContinuousOnAirSeconds(), Random.FRandRange(-1.f, 1.f)));
		}
		const std::size_t Keep = static_cast<std::size_t>(Vans.Num() * HistMode::BearingsPerVan);
		if (Bearings.size() > Keep)
		{
			Bearings.erase(Bearings.begin(), Bearings.end() - static_cast<std::ptrdiff_t>(Keep));
		}
		const HistRules::FFixEstimate Estimate = HistRules::EstimateFix(Bearings);
		if (Estimate.bValid)
		{
			LastFix = Estimate;
		}
		if (HistRules::IsStationFixed(VanConfig, LastFix, Station))
		{
			TriggerFail(TEXT("direction_fix_before_history"));
			return;
		}
	}
	if (LastFix.bValid)
	{
		for (ABharatHistoryDetectionVan* Van : Vans)
		{
			Van->DriveTowards(VanConfig, LastFix.Point, DeltaSeconds);
		}
	}
}

// ---- Checkpoints and failure ---------------------------------------------------------------------------------------

void ABharatHistoryGameMode::SaveCheckpoint(FName Id, FName SpawnPoint)
{
	Checkpoint = FCheckpointSave();
	Checkpoint.Id = Id;
	Checkpoint.SpawnPoint = SpawnPoint;
	Checkpoint.Graph = Graph.Snapshot();
	Checkpoint.Progress = Progress;
	Checkpoint.FailedOptional = FailedOptional;
	for (const UBharatHistoryPlayerComponent* Player : GetPlayers())
	{
		Checkpoint.Items.Add(Player->UserId, Player->GetCarriedItems());
	}
	for (TActorIterator<ABharatHistoryMissionPoint> It(GetWorld()); It; ++It)
	{
		if (It->IsConsumed())
		{
			Checkpoint.Consumed.Add(*It);
		}
	}
	if (Transmitter)
	{
		Checkpoint.Radio = Transmitter->Save();
		Checkpoint.bHasRadio = true;
	}
	if (ABharatHistoryGameState* State = GetHistoryState())
	{
		State->SetCheckpoint(Id, CheckpointCount);
	}
}

void ABharatHistoryGameMode::TriggerFail(FName Trigger)
{
	const ABharatHistoryGameState* State = GetHistoryState();
	if (!Mission || !State || State->GetPhase() != EBharatHistoryPhase::InProgress)
	{
		return;
	}
	const FBharatHistoryFailState* Fail = Mission->FindFailStateByTrigger(Trigger);
	UE_LOG(LogBharatHistory, Log, TEXT("Fail trigger %s"), *Trigger.ToString());
	if (Fail && !Fail->Line.IsNone())
	{
		PlayLine(Fail->Line);
	}
	if (Trigger == HistMode::EscortLost || (Fail && Fail->Consequence == HistMode::FailOptional))
	{
		// Failing a side task never ends the mission; only that task's points are lost.
		bool bAnyFailed = false;
		for (const FBharatHistoryObjective& Objective : Mission->Objectives)
		{
			if (Objective.bOptional && Objective.Kind == EBharatHistoryObjectiveKind::Escort && IsObjectiveActive(Objective))
			{
				FailedOptional.Add(Objective.Id);
				bAnyFailed = true;
			}
		}
		if (bAnyFailed)
		{
			PublishObjectives();
			return;
		}
	}
	RestartFromCheckpoint();
}

void ABharatHistoryGameMode::RestartFromCheckpoint()
{
	++CheckpointRestarts;
	if (!Graph.Restore(Checkpoint.Graph))
	{
		UE_LOG(LogBharatHistory, Error, TEXT("Checkpoint %s does not fit the mission's objectives"), *Checkpoint.Id.ToString());
		return;
	}
	Progress = Checkpoint.Progress;
	FailedOptional = Checkpoint.FailedOptional;
	Held.Reset();
	Abandoned.Reset();
	ActivatedAt.Reset();
	Bearings.clear();
	LastFix = HistRules::FFixEstimate();
	BearingTimer = 0.0;
	Operator.Reset();
	OrphanItems.Reset();
	if (Transmitter && Checkpoint.bHasRadio)
	{
		Transmitter->Restore(Checkpoint.Radio);
	}
	for (TActorIterator<ABharatHistoryMissionPoint> It(GetWorld()); It; ++It)
	{
		It->SetConsumed(Checkpoint.Consumed.Contains(*It));
	}
	for (ABharatHistoryDetectionVan* Van : Vans)
	{
		Van->ResetToStart();
	}
	for (ABharatHistoryPoliceCheck* Check : Checks)
	{
		Check->ResetSuspicion();
	}

	const TArray<UBharatHistoryPlayerComponent*> Players = GetPlayers();
	TMap<FString, TArray<FName>> SavedItems = Checkpoint.Items;
	for (UBharatHistoryPlayerComponent* Player : Players)
	{
		TArray<FName> Items;
		if (!SavedItems.RemoveAndCopyValue(Player->UserId, Items))
		{
			// Joined after the checkpoint.
			const FBharatHistoryLoadout* Loadout = Mission->FindLoadout(Player->GetSideId());
			Items = Loadout ? Loadout->Items : TArray<FName>();
		}
		Player->SetCarriedItems(Items);
		Player->SetSuspicion(0.f);
	}
	// Mission items of someone who has left since go to another player, so the parts still add up.
	for (const TPair<FString, TArray<FName>>& Left : SavedItems)
	{
		for (const FName& Item : Left.Value)
		{
			if (Mission->Mechanics.ContrabandItems.Contains(Item))
			{
				if (Players.Num() > 0)
				{
					Players[0]->AddItem(Item);
				}
				else
				{
					OrphanItems.Add(Item);
				}
			}
		}
	}

	for (UBharatHistoryPlayerComponent* Player : Players)
	{
		APlayerController* Controller = Player->GetController();
		APawn* Pawn = Player->GetPawn();
		if (!Pawn)
		{
			RestartPlayer(Controller);
		}
		else if (const AActor* Start = ChoosePlayerStart(Controller))
		{
			Pawn->TeleportTo(Start->GetActorLocation(), Start->GetActorRotation());
		}
		Player->ClientNotice(LOCTEXT("Restart", "Back to the last checkpoint."));
	}
	ActivateNewObjectives();
}

void ABharatHistoryGameMode::PlayLine(FName LineId)
{
	for (UBharatHistoryPlayerComponent* Player : GetPlayers())
	{
		Player->ClientPlayLine(LineId);
	}
}

// ---- Debrief, quiz and rewards -------------------------------------------------------------------------------------

void ABharatHistoryGameMode::TickDebrief()
{
	if (PhaseSeconds < HistMode::DebriefSeconds)
	{
		return;
	}
	GetHistoryState()->SetPhase(EBharatHistoryPhase::Returning);
	for (UBharatHistoryPlayerComponent* Player : GetPlayers())
	{
		// Someone who skipped the quiz still completed the mission; only the guide licence needs the quiz.
		if (!Player->bQuizDone)
		{
			Player->bQuizDone = true;
			FinishPlayer(*Player);
		}
		Player->ClientReturnToCity();
	}
}

void ABharatHistoryGameMode::HandleQuiz(UBharatHistoryPlayerComponent& Player, const TArray<int32>& Answers)
{
	const ABharatHistoryGameState* State = GetHistoryState();
	if (!Mission || !State || State->GetPhase() != EBharatHistoryPhase::Debrief || Player.bQuizDone || Answers.Num() != Mission->Quiz.Num())
	{
		return;
	}
	int32 Correct = 0;
	for (int32 Index = 0; Index < Answers.Num(); ++Index)
	{
		Correct += Answers[Index] == Mission->Quiz[Index].Answer ? 1 : 0;
	}
	Player.bQuizDone = true;
	Player.bQuizPassed = HistRules::QuizPassed(Correct, Mission->Quiz.Num(), Mission->QuizPassPercent);
	FinishPlayer(Player);
}

HistRules::FMissionResult ABharatHistoryGameMode::GetResult() const
{
	return HistRules::ResolveMission(std::string(TCHAR_TO_UTF8(*Mission->HistoricalOutcome)), Graph.CountCompletedOptional(), CheckpointRestarts,
		Detections, BharatHistoryBridge::ToScoringConfig(Mission->Mechanics));
}

void ABharatHistoryGameMode::FinishPlayer(UBharatHistoryPlayerComponent& Player)
{
	UBharatServerBackendSubsystem* Backend = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;
	const TWeakObjectPtr<UBharatHistoryPlayerComponent> WeakPlayer(&Player);
	if (!Backend || Player.UserId.IsEmpty())
	{
		// Local playtest: the debrief is shown, but nothing is recorded or earned.
		HandleCompleteResult(FBharatRpcResult(), WeakPlayer);
		return;
	}
	++Player.CompleteAttempts;
	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("user_id"), Player.UserId);
	Payload->SetStringField(TEXT("mission_id"), Mission->MissionId.ToString());
	Payload->SetNumberField(TEXT("score"), GetResult().Score);
	Payload->SetNumberField(TEXT("checkpoint_count"), CheckpointCount);
	Payload->SetStringField(TEXT("session_id"), SessionId);
	Payload->SetBoolField(TEXT("quiz_passed"), Player.bQuizPassed);
	Backend->CallServerRpc(TEXT("srv_history_complete"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, WeakPlayer](const FBharatRpcResult& Result)
	{
		HandleCompleteResult(Result, WeakPlayer);
	}));
}

void ABharatHistoryGameMode::HandleCompleteResult(const FBharatRpcResult& Result, TWeakObjectPtr<UBharatHistoryPlayerComponent> Player)
{
	if (!Player.IsValid())
	{
		return;
	}
	const bool bRecorded = !Player->UserId.IsEmpty();
	if (!Result.bOk && bRecorded && Player->CompleteAttempts < HistMode::MaxCompleteAttempts)
	{
		// The backend keys a completion by session and user, so asking again can never reward twice.
		UE_LOG(LogBharatHistory, Warning, TEXT("srv_history_complete failed (%s); trying again"), *Result.Reason);
		FTimerHandle Retry;
		GetWorldTimerManager().SetTimer(Retry, FTimerDelegate::CreateWeakLambda(this, [this, Player]()
		{
			if (Player.IsValid())
			{
				FinishPlayer(*Player);
			}
		}), 3.f * static_cast<float>(Player->CompleteAttempts), false);
		return;
	}
	const HistRules::FMissionResult Mine = GetResult();
	FBharatHistoryCompletion Completion;
	Completion.MissionId = Mission->MissionId;
	Completion.Outcome = UTF8_TO_TCHAR(Mine.Outcome.c_str());
	Completion.Score = Mine.Score;
	Completion.CheckpointCount = CheckpointCount;
	Completion.bQuizPassed = Player->bQuizPassed;
	if (Result.bOk)
	{
		Completion.Rewards = Mission->Rewards;
	}
	else if (bRecorded)
	{
		UE_LOG(LogBharatHistory, Error, TEXT("Completion of %s was not recorded: %s"), *Mission->MissionId.ToString(), *Result.Reason);
		Player->ClientNotice(LOCTEXT("NotRecorded", "Your result could not be saved. Please report this."));
	}
	Player->ClientMissionCompleted(Completion);
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatHistoryCompleteObjectiveCommand(
	TEXT("Bharat.History.CompleteObjective"),
	TEXT("Bharat.History.CompleteObjective [ObjectiveId]: completes one active objective, or all of them. Server only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ABharatHistoryGameMode* GameMode = World ? World->GetAuthGameMode<ABharatHistoryGameMode>() : nullptr;
		if (!GameMode)
		{
			return;
		}
		TArray<FName> Targets = GameMode->GetActiveObjectives();
		if (Args.Num() > 0)
		{
			Targets = {FName(*Args[0])};
		}
		for (const FName& Id : Targets)
		{
			GameMode->AddObjectiveProgress(Id, MAX_int32);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBharatHistoryFailCommand(
	TEXT("Bharat.History.Fail"),
	TEXT("Bharat.History.Fail <Trigger>: raises a fail trigger, for example searched_with_contraband. Server only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ABharatHistoryGameMode* GameMode = World ? World->GetAuthGameMode<ABharatHistoryGameMode>() : nullptr;
		if (GameMode && Args.Num() > 0)
		{
			GameMode->TriggerFail(FName(*Args[0]));
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
