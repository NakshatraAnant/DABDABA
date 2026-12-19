// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHistoryGameMode.h"

#include "AIController.h"
#include "Backend/DabdabaBackendTypes.h"
#include "Backend/DabdabaServerBackendSubsystem.h"
#include "Character/DabdabaAppearance.h"
#include "Character/DabdabaCharacter.h"
#include "Combat/DabdabaCombatComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "History/DabdabaHistoryDetectionVan.h"
#include "History/DabdabaHistoryGameState.h"
#include "History/DabdabaHistoryMissionDefinition.h"
#include "History/DabdabaHistoryMissionPoint.h"
#include "History/DabdabaHistoryPlayerComponent.h"
#include "History/DabdabaHistoryPoliceCheck.h"
#include "History/DabdabaHistoryRulesBridge.h"
#include "History/DabdabaHistorySubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Story/DabdabaAncestorLibrary.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "DabdabaHistory"

namespace HistRules = dabdaba::rules::history;

namespace DabdabaHistoryGameModePrivate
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

namespace HistMode = DabdabaHistoryGameModePrivate;

ADabdabaHistoryGameMode::ADabdabaHistoryGameMode()
{
	GameStateClass = ADabdabaHistoryGameState::StaticClass();
	PlayerControllerClass = ADabdabaPlayerController::StaticClass();
	PlayerStateClass = ADabdabaPlayerState::StaticClass();
	DefaultPawnClass = ADabdabaCharacter::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = HistMode::TickSeconds;
}

// ---- Setup ---------------------------------------------------------------------------------------------------------

void ADabdabaHistoryGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	const FName MissionId(*HistMode::ReadSetting(Options, TEXT("mission"), TEXT("HistoryMission="), TEXT("DABDABA_HISTORY_MISSION_ID")));
	SessionId = HistMode::ReadSetting(Options, TEXT("session"), TEXT("HistorySession="), TEXT("DABDABA_HISTORY_SESSION_ID"));

	UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	UDabdabaHistoryMissionDefinition* Definition = History ? History->GetMission(MissionId) : nullptr;
	if (!Definition || !Definition->bFullyAuthored || History->GetRuleProblems(MissionId).Num() > 0)
	{
		// A mission the rules reject must never run, whoever asked for it. Without a mission every join is refused.
		ErrorMessage = FString::Printf(TEXT("History mission '%s' cannot run"), *MissionId.ToString());
		UE_LOG(LogDabdabaHistory, Error, TEXT("%s"), *ErrorMessage);
		return;
	}
	Mission = Definition;
	History->SetActiveMission(Definition);

	std::vector<HistRules::FObjectiveNode> Nodes;
	for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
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
	RadioConfig = DabdabaHistoryBridge::ToRadioConfig(Mission->Mechanics);
	VanConfig = DabdabaHistoryBridge::ToDirectionFindingConfig(Mission->Mechanics);
	StealthConfig = DabdabaHistoryBridge::ToStealthConfig(Mission->Mechanics);
	for (const FDabdabaHistoryFailState& Fail : Mission->FailStates)
	{
		FailLines.Add(Fail.Line);
	}
	Random.GenerateNewSeed();
}

void ADabdabaHistoryGameMode::InitGameState()
{
	Super::InitGameState();
	ADabdabaHistoryGameState* State = GetHistoryState();
	if (State && Mission)
	{
		State->SetMissionId(Mission->MissionId);
	}
}

void ADabdabaHistoryGameMode::StartPlay()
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

	Transmitter = ADabdabaHistoryTransmitter::Find(World);
	if (Transmitter)
	{
		Transmitter->Configure(RadioConfig, Random.RandHelper(MAX_int32));
	}
	for (TActorIterator<ADabdabaHistoryDetectionVan> It(World); It && Vans.Num() < VanConfig.VanCount; ++It)
	{
		Vans.Add(*It);
	}
	for (TActorIterator<ADabdabaHistoryPoliceCheck> It(World); It; ++It)
	{
		Checks.Add(*It);
	}

	// Report level mistakes at start instead of leaving players stuck at an objective half an hour in.
	for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
	{
		const bool bNeedsPoint = Objective.TargetKind == EDabdabaHistoryTargetKind::Location || Objective.Kind == EDabdabaHistoryObjectiveKind::Speak;
		if (bNeedsPoint && !Objective.bFinal && !ADabdabaHistoryMissionPoint::Find(World, Objective.Target))
		{
			UE_LOG(LogDabdabaHistory, Error, TEXT("The level has no mission point '%s' for objective %s"), *Objective.Target.ToString(), *Objective.Id.ToString());
		}
	}
	PublishObjectives();
}

void ADabdabaHistoryGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
	}
	if (UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this))
	{
		History->SetActiveMission(nullptr);
	}
	Super::EndPlay(EndPlayReason);
}

ADabdabaHistoryGameState* ADabdabaHistoryGameMode::GetHistoryState() const
{
	return GetGameState<ADabdabaHistoryGameState>();
}

TArray<UDabdabaHistoryPlayerComponent*> ADabdabaHistoryGameMode::GetPlayers() const
{
	TArray<UDabdabaHistoryPlayerComponent*> Result;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (UDabdabaHistoryPlayerComponent* Player = FindPlayer(It->Get()))
		{
			Result.Add(Player);
		}
	}
	return Result;
}

UDabdabaHistoryPlayerComponent* ADabdabaHistoryGameMode::FindPlayer(const AController* Controller) const
{
	return Controller ? Controller->FindComponentByClass<UDabdabaHistoryPlayerComponent>() : nullptr;
}

UDabdabaHistoryPlayerComponent* ADabdabaHistoryGameMode::FindTrunkCarrier() const
{
	for (UDabdabaHistoryPlayerComponent* Player : GetPlayers())
	{
		if (Player->HasItem(HistMode::TrunkItem))
		{
			return Player;
		}
	}
	return nullptr;
}

// ---- Sensitivity rules at run time ---------------------------------------------------------------------------------

void ADabdabaHistoryGameMode::ProtectActor(AActor* Actor) const
{
	if (!Actor || !Mission)
	{
		return;
	}
	// A second line of defence behind UDabdabaHistorySubsystem::IsDamageAllowed, which Combat asks first.
	const bool bProtected = HistRules::IsAlwaysProtected(DabdabaHistoryBridge::RoleOf(Actor));
	if (bProtected || (Actor->IsA<APawn>() && !Mission->AllowsPlayerViolence()))
	{
		Actor->SetCanBeDamaged(false);
	}
}

void ADabdabaHistoryGameMode::GiveLoadout(UDabdabaHistoryPlayerComponent& Player, FName SideId)
{
	const FDabdabaHistoryLoadout* Loadout = Mission->FindLoadout(SideId);
	const bool bWeapons = Loadout && Loadout->Weapons.Num() > 0 && Mission->AllowsPlayerViolence() && !bUnarmed;
	Player.SetSide(SideId, Loadout && !bPresentDay ? Loadout->Clothing : TArray<FName>(), bWeapons);
	Player.SetCarriedItems(Loadout ? Loadout->Items : TArray<FName>());
	ApplyWeapons(Player);
}

void ADabdabaHistoryGameMode::ApplyWeapons(const UDabdabaHistoryPlayerComponent& Player) const
{
	const APawn* Pawn = Player.GetPawn();
	UDabdabaCombatComponent* Combat = Pawn ? Pawn->FindComponentByClass<UDabdabaCombatComponent>() : nullptr;
	if (!Combat)
	{
		return;
	}
	// Replaces what the character owns in the city for this session only: nothing modern enters the period.
	const FDabdabaHistoryLoadout* Loadout = Player.AreWeaponsEnabled() ? Mission->FindLoadout(Player.GetSideId()) : nullptr;
	Combat->Holster();
	Combat->SetInventory(Loadout ? Loadout->Weapons : TArray<FName>(), TMap<FName, int32>(), false);
	// An empty inventory still leaves fists; restrained characters cannot hit, draw or fire at all.
	Combat->SetRestrained(!Player.AreWeaponsEnabled());
}

void ADabdabaHistoryGameMode::ApplyLook(const UDabdabaHistoryPlayerComponent& Player) const
{
	const APawn* Pawn = Player.GetPawn();
	UDabdabaAppearanceComponent* Appearance = Pawn ? Pawn->FindComponentByClass<UDabdabaAppearanceComponent>() : nullptr;
	if (!Appearance)
	{
		return;
	}
	const FDabdabaAppearance Hero = Player.HeroLook.IsValid() ? UDabdabaAppearanceLibrary::FromJson(*Player.HeroLook) : Appearance->GetAppearance();
	FDabdabaAppearance Ancestor;
	if (!bPresentDay && UDabdabaAncestorLibrary::MakeAncestor(this, Hero, Mission->Ancestor, Ancestor))
	{
		Appearance->SetStoryAppearance(Ancestor);
	}
	else if (Player.HeroLook.IsValid())
	{
		Appearance->SetAppearance(Hero);
	}
}

void ADabdabaHistoryGameMode::RefreshPlayers()
{
	const ADabdabaHistoryGameState* State = GetHistoryState();
	if (!State || (State->IsPresentDay() == bPresentDay && State->IsUnarmed() == bUnarmed))
	{
		return;
	}
	const bool bTimeChanged = State->IsPresentDay() != bPresentDay;
	bPresentDay = State->IsPresentDay();
	bUnarmed = State->IsUnarmed();
	for (UDabdabaHistoryPlayerComponent* Player : GetPlayers())
	{
		const FDabdabaHistoryLoadout* Loadout = Mission->FindLoadout(Player->GetSideId());
		Player->SetSide(Player->GetSideId(), Loadout && !bPresentDay ? Loadout->Clothing : TArray<FName>(), Loadout && Loadout->Weapons.Num() > 0 && Mission->AllowsPlayerViolence() && !bUnarmed);
		ApplyWeapons(*Player);
		if (bTimeChanged)
		{
			ApplyLook(*Player);
		}
	}
}

// ---- Joining and leaving -------------------------------------------------------------------------------------------

void ADabdabaHistoryGameMode::PreLoginAsync(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, const FOnPreLoginCompleteDelegate& OnComplete)
{
	FString Error;
	PreLogin(Options, Address, UniqueId, Error);
	const FString Ticket = UGameplayStatics::ParseOption(Options, TEXT("ticket"));
	if (Error.IsEmpty() && (!Mission || Ticket.IsEmpty() || Ticket.Len() > HistMode::MaxTicketLength))
	{
		Error = TEXT("This flashback needs an invitation.");
	}
	UDabdabaServerBackendSubsystem* Backend = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;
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
	Backend->CallServerRpc(TEXT("srv_history_session_ticket"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, Ticket, OnComplete](const FDabdabaRpcResult& Result)
	{
		FDabdabaHistoryTicketInfo Info;
		const bool bValid = Result.bOk && FDabdabaHistoryTicketInfo::FromJson(Result.Payload, Info) && Info.MissionId == Mission->MissionId;
		// A fixed local server has no session id of its own and takes it from the first valid ticket.
		if (bValid && SessionId.IsEmpty())
		{
			SessionId = Info.SessionId;
		}
		if (!bValid || Info.SessionId != SessionId)
		{
			// The ticket itself is never logged.
			UE_LOG(LogDabdabaHistory, Warning, TEXT("Refused a join: %s"), Result.bOk ? TEXT("the ticket is for another session") : *Result.Reason);
			OnComplete.ExecuteIfBound(TEXT("This invitation is not valid any more."));
			return;
		}
		ValidTickets.Add(Ticket, Info);
		OnComplete.ExecuteIfBound(FString());
	}));
}

FString ADabdabaHistoryGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString Error = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	if (!Error.IsEmpty())
	{
		return Error;
	}
	const FDabdabaHistoryTicketInfo* Info = ValidTickets.Find(UGameplayStatics::ParseOption(Options, TEXT("ticket")));
	// Only a standalone playtest (one machine, no network) may run without a ticket, and it earns nothing.
	if (!Mission || (!Info && GetNetMode() != NM_Standalone))
	{
		return TEXT("This flashback needs an invitation.");
	}

	int32 Others = 0;
	for (UDabdabaHistoryPlayerComponent* Player : GetPlayers())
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

	UDabdabaHistoryPlayerComponent* Player = NewObject<UDabdabaHistoryPlayerComponent>(NewPlayerController, TEXT("DabdabaHistoryPlayer"));
	Player->UserId = Info ? Info->UserId : FString();
	Player->HeroLook = Info ? Info->HeroLook : nullptr;
	Player->SetHeroName(Info ? Info->HeroName : FString());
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

void ADabdabaHistoryGameMode::Logout(AController* Exiting)
{
	UDabdabaHistoryPlayerComponent* Leaving = FindPlayer(Exiting);
	if (Leaving && Mission)
	{
		if (Operator == Leaving && Transmitter)
		{
			Transmitter->SetOnAir(false);
			Operator.Reset();
		}
		// Mission items stay with the group, so a lost connection never makes the mission impossible to finish.
		UDabdabaHistoryPlayerComponent* Heir = nullptr;
		for (UDabdabaHistoryPlayerComponent* Other : GetPlayers())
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

AActor* ADabdabaHistoryGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (ADabdabaHistoryMissionPoint* Point = ADabdabaHistoryMissionPoint::Find(GetWorld(), Checkpoint.SpawnPoint))
	{
		return Point;
	}
	for (TActorIterator<ADabdabaHistoryMissionPoint> It(GetWorld()); It; ++It)
	{
		if (It->Kind == EDabdabaHistoryPointKind::Spawn)
		{
			return *It;
		}
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}

void ADabdabaHistoryGameMode::FinishRestartPlayer(AController* NewPlayer, const FRotator& StartRotation)
{
	Super::FinishRestartPlayer(NewPlayer, StartRotation);
	const UDabdabaHistoryPlayerComponent* Player = FindPlayer(NewPlayer);
	if (Player && Mission)
	{
		ProtectActor(Player->GetPawn());
		ApplyWeapons(*Player);
		ApplyLook(*Player);
	}
}

// ---- Phases --------------------------------------------------------------------------------------------------------

void ADabdabaHistoryGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickShutdown(DeltaSeconds);
	const ADabdabaHistoryGameState* State = GetHistoryState();
	if (!Mission || !State)
	{
		return;
	}
	PhaseSeconds += DeltaSeconds;
	switch (State->GetPhase())
	{
	case EDabdabaHistoryPhase::WaitingForPlayers:
		TickLobby();
		break;
	case EDabdabaHistoryPhase::InProgress:
		TickObjectives(DeltaSeconds);
		TickBroadcast(DeltaSeconds);
		TickPolice(DeltaSeconds);
		TickVans(DeltaSeconds);
		break;
	case EDabdabaHistoryPhase::Ending:
		TickObjectives(DeltaSeconds);
		break;
	case EDabdabaHistoryPhase::Debrief:
		TickDebrief();
		break;
	case EDabdabaHistoryPhase::Returning:
		// Players are on their way back; TickShutdown ends the empty server.
		break;
	}
}

void ADabdabaHistoryGameMode::TickLobby()
{
	const TArray<UDabdabaHistoryPlayerComponent*> Players = GetPlayers();
	if (Players.Num() == 0)
	{
		PhaseSeconds = 0.f;
		return;
	}
	const bool bWaiting = Players.ContainsByPredicate([](const UDabdabaHistoryPlayerComponent* Player) { return !Player->bReady; });
	if (!bWaiting || PhaseSeconds >= HistMode::LobbySeconds)
	{
		StartMission();
	}
}

void ADabdabaHistoryGameMode::TickShutdown(float DeltaSeconds)
{
	if (GetNetMode() != NM_DedicatedServer)
	{
		return;
	}
	EmptyServerSeconds = GetNumPlayers() > 0 ? 0.f : EmptyServerSeconds + DeltaSeconds;
	if (EmptyServerSeconds >= (bHadPlayers ? HistMode::EmptyExitSeconds : HistMode::NeverJoinedExitSeconds))
	{
		// Session servers cost money for every minute they run, so an empty one ends itself.
		UE_LOG(LogDabdabaHistory, Log, TEXT("The history session is empty: shutting down"));
		EmptyServerSeconds = 0.f;
		FPlatformMisc::RequestExit(false);
	}
}

void ADabdabaHistoryGameMode::StartMission()
{
	PhaseSeconds = 0.f;
	GetHistoryState()->SetPhase(EDabdabaHistoryPhase::InProgress);
	SaveCheckpoint(NAME_None, NAME_None);
	ActivateNewObjectives();
}

// ---- Objectives ----------------------------------------------------------------------------------------------------

bool ADabdabaHistoryGameMode::IsObjectiveActive(const FDabdabaHistoryObjective& Objective) const
{
	return Graph.GetState(HistMode::ToStd(Objective.Id)) == HistRules::EObjectiveState::Active && !FailedOptional.Contains(Objective.Id);
}

TArray<FName> ADabdabaHistoryGameMode::GetActiveObjectives() const
{
	TArray<FName> Result;
	if (Mission)
	{
		for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
		{
			if (IsObjectiveActive(Objective))
			{
				Result.Add(Objective.Id);
			}
		}
	}
	return Result;
}

void ADabdabaHistoryGameMode::TickObjectives(float DeltaSeconds)
{
	for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
	{
		if (!IsObjectiveActive(Objective))
		{
			continue;
		}
		switch (Objective.Kind)
		{
		case EDabdabaHistoryObjectiveKind::Reach:
		case EDabdabaHistoryObjectiveKind::StealthAvoid:
		case EDabdabaHistoryObjectiveKind::Witness:
		case EDabdabaHistoryObjectiveKind::Defend:
		case EDabdabaHistoryObjectiveKind::Capture:
			TickPresence(Objective, DeltaSeconds);
			break;
		case EDabdabaHistoryObjectiveKind::Escort:
			TickEscort(Objective);
			break;
		default:
			// Speak, gather, interact, broadcast and defeat advance on their own events.
			break;
		}
	}
}

void ADabdabaHistoryGameMode::TickPresence(const FDabdabaHistoryObjective& Objective, float DeltaSeconds)
{
	const ADabdabaHistoryMissionPoint* Point = ADabdabaHistoryMissionPoint::Find(GetWorld(), Objective.Target);
	if (!Point)
	{
		return;
	}
	const TArray<UDabdabaHistoryPlayerComponent*> Players = GetPlayers();
	const auto IsInside = [Point](const UDabdabaHistoryPlayerComponent* Player)
	{
		const APawn* Pawn = Player->GetPawn();
		return Pawn && Point->Contains(Pawn->GetActorLocation());
	};
	bool bInside = Players.ContainsByPredicate(IsInside);

	if (Objective.Kind == EDabdabaHistoryObjectiveKind::StealthAvoid)
	{
		// What has to stay hidden must arrive, not just a friend who carries nothing.
		const bool bCarrierOutside = Players.ContainsByPredicate([this, &IsInside](const UDabdabaHistoryPlayerComponent* Player)
		{
			return Player->CountContraband(Mission->Mechanics) > 0 && !IsInside(Player);
		});
		bInside = bInside && !bCarrierOutside;
		if (bInside && Transmitter && Transmitter->IsPacked())
		{
			if (UDabdabaHistoryPlayerComponent* Carrier = FindTrunkCarrier())
			{
				Carrier->RemoveItem(HistMode::TrunkItem);
				Transmitter->Unpack(Point->GetActorTransform());
			}
		}
	}
	else if (Objective.Kind == EDabdabaHistoryObjectiveKind::Capture && bInside)
	{
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(DabdabaHistoryTags::Enemy) && Point->Contains(It->GetActorLocation()))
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
	else if (Objective.Kind == EDabdabaHistoryObjectiveKind::Defend && HeldSeconds > 0.f)
	{
		const float EmptyFor = Abandoned.FindRef(Objective.Id) + DeltaSeconds;
		Abandoned.Add(Objective.Id, EmptyFor);
		if (EmptyFor >= HistMode::DefendLostSeconds)
		{
			TriggerFail(TEXT("defend_point_lost"));
		}
	}
}

APawn* ADabdabaHistoryGameMode::FindEscorted(FName ObjectiveId) const
{
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		if (It->ActorHasTag(DabdabaHistoryTags::Escort) && It->ActorHasTag(ObjectiveId))
		{
			return *It;
		}
	}
	return nullptr;
}

void ADabdabaHistoryGameMode::TickEscort(const FDabdabaHistoryObjective& Objective)
{
	APawn* Escorted = FindEscorted(Objective.Id);
	if (!Escorted)
	{
		TriggerFail(HistMode::EscortLost);
		return;
	}
	const ADabdabaHistoryMissionPoint* Point = ADabdabaHistoryMissionPoint::Find(GetWorld(), Objective.Target);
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
	for (const UDabdabaHistoryPlayerComponent* Player : GetPlayers())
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

void ADabdabaHistoryGameMode::AddObjectiveProgress(FName ObjectiveId, int32 Amount)
{
	const FDabdabaHistoryObjective* Objective = Mission ? Mission->FindObjective(ObjectiveId) : nullptr;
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

void ADabdabaHistoryGameMode::CompleteObjective(FName ObjectiveId)
{
	const FDabdabaHistoryObjective* Objective = Mission->FindObjective(ObjectiveId);
	if (!Objective || !Graph.Complete(HistMode::ToStd(ObjectiveId)))
	{
		return;
	}
	Progress.Add(ObjectiveId, Objective->Count);
	if (Objective->Kind == EDabdabaHistoryObjectiveKind::Broadcast && Transmitter)
	{
		Transmitter->SetOnAir(false);
		Operator.Reset();
	}
	UE_LOG(LogDabdabaHistory, Log, TEXT("Objective complete: %s"), *ObjectiveId.ToString());
	if (const FDabdabaHistoryCheckpoint* Reached = Mission->FindCheckpointAfter(ObjectiveId))
	{
		++CheckpointCount;
		SaveCheckpoint(Reached->Id, Reached->SpawnPoint);
	}
	if (Graph.IsMissionComplete())
	{
		PublishObjectives();
		PhaseSeconds = 0.f;
		GetHistoryState()->SetPhase(EDabdabaHistoryPhase::Debrief);
		return;
	}
	ActivateNewObjectives();
}

void ADabdabaHistoryGameMode::ActivateNewObjectives()
{
	bool bFinalActive = false;
	for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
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
			for (const FDabdabaHistoryDialogueLine& Line : Mission->GetDialogueForObjective(Objective.Id))
			{
				if (!FailLines.Contains(Line.Id))
				{
					PlayLine(Line.Id);
				}
			}
		}
	}
	PublishObjectives();
	if (bFinalActive && GetHistoryState()->GetPhase() == EDabdabaHistoryPhase::InProgress)
	{
		// Every mission ends at the real place as it is now (docs/05).
		PhaseSeconds = 0.f;
		GetHistoryState()->SetPhase(EDabdabaHistoryPhase::Ending);
		RefreshPlayers();
	}
}

void ADabdabaHistoryGameMode::PublishObjectives()
{
	ADabdabaHistoryGameState* State = GetHistoryState();
	if (!State)
	{
		return;
	}
	TArray<FDabdabaHistoryObjectiveStatus> Statuses;
	for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
	{
		FDabdabaHistoryObjectiveStatus Status;
		Status.Id = Objective.Id;
		Status.Target = Objective.Count;
		Status.Progress = Progress.FindRef(Objective.Id);
		if (Graph.GetState(HistMode::ToStd(Objective.Id)) == HistRules::EObjectiveState::Complete)
		{
			Status.State = EDabdabaHistoryObjectiveState::Complete;
		}
		else if (IsObjectiveActive(Objective))
		{
			Status.State = EDabdabaHistoryObjectiveState::Active;
		}
		Statuses.Add(Status);
	}
	State->SetObjectives(Statuses);
	RefreshPlayers();
}

// ---- Requests ------------------------------------------------------------------------------------------------------

bool ADabdabaHistoryGameMode::IsInReach(const UDabdabaHistoryPlayerComponent& Player, const AActor& Target) const
{
	const APawn* Pawn = Player.GetPawn();
	return Pawn && FVector::DistSquared(Pawn->GetActorLocation(), Target.GetActorLocation()) <= FMath::Square(Mission->Mechanics.InteractRangeM * 100.f);
}

void ADabdabaHistoryGameMode::HandleInteract(UDabdabaHistoryPlayerComponent& Player, AActor& Target)
{
	const ADabdabaHistoryGameState* State = GetHistoryState();
	if (!Mission || !State || State->GetPhase() != EDabdabaHistoryPhase::InProgress || !IsInReach(Player, Target))
	{
		return;
	}
	ADabdabaHistoryMissionPoint* Point = Cast<ADabdabaHistoryMissionPoint>(&Target);
	const bool bRadio = Transmitter && &Target == Transmitter.Get() && !Transmitter->IsPacked();
	if (!Point && !bRadio)
	{
		return;
	}
	if (Point && Point->Kind == EDabdabaHistoryPointKind::Container)
	{
		if (!Player.HasItem(Point->ItemId) && Mission->Mechanics.ConcealmentItems.Contains(Point->ItemId))
		{
			Player.AddItem(Point->ItemId);
		}
		return;
	}

	for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
	{
		if (!IsObjectiveActive(Objective))
		{
			continue;
		}
		if (Point && Objective.Kind == EDabdabaHistoryObjectiveKind::Gather && Point->Kind == EDabdabaHistoryPointKind::GatherItem
			&& Point->ItemId == Objective.Target && !Point->IsConsumed())
		{
			Point->SetConsumed(true);
			Player.AddItem(Point->ItemId);
			AddObjectiveProgress(Objective.Id);
			return;
		}
		if (Point && Point->PointId == Objective.Target
			&& (Objective.Kind == EDabdabaHistoryObjectiveKind::Speak || Objective.Kind == EDabdabaHistoryObjectiveKind::Interact))
		{
			AddObjectiveProgress(Objective.Id);
			return;
		}
		if (bRadio && Objective.Kind == EDabdabaHistoryObjectiveKind::Interact && Objective.Target == HistMode::TransmitterTarget)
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
			for (const FDabdabaHistoryObjective& Gather : Mission->Objectives)
			{
				if (Gather.Kind == EDabdabaHistoryObjectiveKind::Gather && Player.HasItem(Gather.Target) && Transmitter->InstallPart(Gather.Target))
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

void ADabdabaHistoryGameMode::HandleChooseSide(UDabdabaHistoryPlayerComponent& Player, FName SideId)
{
	const ADabdabaHistoryGameState* State = GetHistoryState();
	if (!Mission || !State || State->GetPhase() != EDabdabaHistoryPhase::WaitingForPlayers)
	{
		return;
	}
	const FDabdabaHistorySide* Side = Mission->Sides.FindByPredicate([SideId](const FDabdabaHistorySide& Candidate) { return Candidate.Id == SideId; });
	if (Side && Side->bPlayable)
	{
		GiveLoadout(Player, SideId);
	}
}

void ADabdabaHistoryGameMode::HandleEnemyDefeated(AActor* Enemy)
{
	if (!Mission || !Enemy || !Mission->AllowsPlayerViolence())
	{
		return;
	}
	const HistRules::EActorRole EnemyRole = DabdabaHistoryBridge::RoleOf(Enemy);
	if (EnemyRole != HistRules::EActorRole::EnemyCombatant && EnemyRole != HistRules::EActorRole::EnemyVessel)
	{
		return;
	}
	for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
	{
		if (Objective.Kind == EDabdabaHistoryObjectiveKind::Defeat && IsObjectiveActive(Objective) && Enemy->ActorHasTag(Objective.Target))
		{
			AddObjectiveProgress(Objective.Id);
			return;
		}
	}
}

// ---- Radio ---------------------------------------------------------------------------------------------------------

const FDabdabaHistoryObjective* ADabdabaHistoryGameMode::FindActiveBroadcast() const
{
	return Mission->Objectives.FindByPredicate([this](const FDabdabaHistoryObjective& Objective)
	{
		return Objective.Kind == EDabdabaHistoryObjectiveKind::Broadcast && IsObjectiveActive(Objective);
	});
}

void ADabdabaHistoryGameMode::HandleSetOnAir(UDabdabaHistoryPlayerComponent& Player, bool bOn)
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
	const FDabdabaHistoryObjective* Broadcast = FindActiveBroadcast();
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

void ADabdabaHistoryGameMode::TickBroadcast(float DeltaSeconds)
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
	const FDabdabaHistoryObjective* Broadcast = FindActiveBroadcast();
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

void ADabdabaHistoryGameMode::TickPolice(float DeltaSeconds)
{
	if (Checks.Num() == 0)
	{
		return;
	}
	const FDabdabaHistoryMechanics& Mechanics = Mission->Mechanics;
	const bool bStealthActive = Mission->Objectives.ContainsByPredicate([this](const FDabdabaHistoryObjective& Objective)
	{
		return Objective.Kind == EDabdabaHistoryObjectiveKind::StealthAvoid && IsObjectiveActive(Objective);
	});

	for (UDabdabaHistoryPlayerComponent* Player : GetPlayers())
	{
		ADabdabaHistoryPoliceCheck::FSubject Subject;
		Subject.Pawn = Player->GetPawn();
		Subject.Contraband = Player->CountContraband(Mechanics);
		Subject.Concealment = Player->GetConcealment(Mechanics);
		if (!Subject.Pawn || (!bStealthActive && Subject.Contraband == 0))
		{
			Player->SetSuspicion(0.f);
			continue;
		}
		double Highest = 0.0;
		for (ADabdabaHistoryPoliceCheck* Check : Checks)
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
	for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
	{
		if (Objective.Kind != EDabdabaHistoryObjectiveKind::Escort || !IsObjectiveActive(Objective))
		{
			continue;
		}
		ADabdabaHistoryPoliceCheck::FSubject Subject;
		Subject.Pawn = FindEscorted(Objective.Id);
		Subject.Contraband = Mechanics.EscortContraband;
		Subject.Concealment = Mechanics.EscortConcealment;
		for (ADabdabaHistoryPoliceCheck* Check : Checks)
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

void ADabdabaHistoryGameMode::TickVans(float DeltaSeconds)
{
	const bool bHunting = Transmitter && Vans.Num() > 0 && Mission->Mechanics.VansActiveDuring.ContainsByPredicate([this](const FName& Id)
	{
		const FDabdabaHistoryObjective* Objective = Mission->FindObjective(Id);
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
		const HistRules::FVec2 Station = DabdabaHistoryBridge::ToMetres2D(Transmitter->GetActorLocation());
		for (const ADabdabaHistoryDetectionVan* Van : Vans)
		{
			Bearings.push_back(HistRules::TakeBearing(VanConfig, DabdabaHistoryBridge::ToMetres2D(Van->GetActorLocation()), Station,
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
		for (ADabdabaHistoryDetectionVan* Van : Vans)
		{
			Van->DriveTowards(VanConfig, LastFix.Point, DeltaSeconds);
		}
	}
}

// ---- Checkpoints and failure ---------------------------------------------------------------------------------------

void ADabdabaHistoryGameMode::SaveCheckpoint(FName Id, FName SpawnPoint)
{
	Checkpoint = FCheckpointSave();
	Checkpoint.Id = Id;
	Checkpoint.SpawnPoint = SpawnPoint;
	Checkpoint.Graph = Graph.Snapshot();
	Checkpoint.Progress = Progress;
	Checkpoint.FailedOptional = FailedOptional;
	for (const UDabdabaHistoryPlayerComponent* Player : GetPlayers())
	{
		Checkpoint.Items.Add(Player->UserId, Player->GetCarriedItems());
	}
	for (TActorIterator<ADabdabaHistoryMissionPoint> It(GetWorld()); It; ++It)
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
	if (ADabdabaHistoryGameState* State = GetHistoryState())
	{
		State->SetCheckpoint(Id, CheckpointCount);
	}
}

void ADabdabaHistoryGameMode::TriggerFail(FName Trigger)
{
	const ADabdabaHistoryGameState* State = GetHistoryState();
	if (!Mission || !State || State->GetPhase() != EDabdabaHistoryPhase::InProgress)
	{
		return;
	}
	const FDabdabaHistoryFailState* Fail = Mission->FindFailStateByTrigger(Trigger);
	UE_LOG(LogDabdabaHistory, Log, TEXT("Fail trigger %s"), *Trigger.ToString());
	if (Fail && !Fail->Line.IsNone())
	{
		PlayLine(Fail->Line);
	}
	if (Trigger == HistMode::EscortLost || (Fail && Fail->Consequence == HistMode::FailOptional))
	{
		// Failing a side task never ends the mission; only that task's points are lost.
		bool bAnyFailed = false;
		for (const FDabdabaHistoryObjective& Objective : Mission->Objectives)
		{
			if (Objective.bOptional && Objective.Kind == EDabdabaHistoryObjectiveKind::Escort && IsObjectiveActive(Objective))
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

void ADabdabaHistoryGameMode::RestartFromCheckpoint()
{
	++CheckpointRestarts;
	if (!Graph.Restore(Checkpoint.Graph))
	{
		UE_LOG(LogDabdabaHistory, Error, TEXT("Checkpoint %s does not fit the mission's objectives"), *Checkpoint.Id.ToString());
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
	for (TActorIterator<ADabdabaHistoryMissionPoint> It(GetWorld()); It; ++It)
	{
		It->SetConsumed(Checkpoint.Consumed.Contains(*It));
	}
	for (ADabdabaHistoryDetectionVan* Van : Vans)
	{
		Van->ResetToStart();
	}
	for (ADabdabaHistoryPoliceCheck* Check : Checks)
	{
		Check->ResetSuspicion();
	}

	const TArray<UDabdabaHistoryPlayerComponent*> Players = GetPlayers();
	TMap<FString, TArray<FName>> SavedItems = Checkpoint.Items;
	for (UDabdabaHistoryPlayerComponent* Player : Players)
	{
		TArray<FName> Items;
		if (!SavedItems.RemoveAndCopyValue(Player->UserId, Items))
		{
			// Joined after the checkpoint.
			const FDabdabaHistoryLoadout* Loadout = Mission->FindLoadout(Player->GetSideId());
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

	for (UDabdabaHistoryPlayerComponent* Player : Players)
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

void ADabdabaHistoryGameMode::PlayLine(FName LineId)
{
	for (UDabdabaHistoryPlayerComponent* Player : GetPlayers())
	{
		Player->ClientPlayLine(LineId);
	}
}

// ---- Debrief, quiz and rewards -------------------------------------------------------------------------------------

void ADabdabaHistoryGameMode::TickDebrief()
{
	if (PhaseSeconds < HistMode::DebriefSeconds)
	{
		return;
	}
	GetHistoryState()->SetPhase(EDabdabaHistoryPhase::Returning);
	for (UDabdabaHistoryPlayerComponent* Player : GetPlayers())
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

void ADabdabaHistoryGameMode::HandleQuiz(UDabdabaHistoryPlayerComponent& Player, const TArray<int32>& Answers)
{
	const ADabdabaHistoryGameState* State = GetHistoryState();
	if (!Mission || !State || State->GetPhase() != EDabdabaHistoryPhase::Debrief || Player.bQuizDone || Answers.Num() != Mission->Quiz.Num())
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

HistRules::FMissionResult ADabdabaHistoryGameMode::GetResult() const
{
	return HistRules::ResolveMission(std::string(TCHAR_TO_UTF8(*Mission->HistoricalOutcome)), Graph.CountCompletedOptional(), CheckpointRestarts,
		Detections, DabdabaHistoryBridge::ToScoringConfig(Mission->Mechanics));
}

void ADabdabaHistoryGameMode::FinishPlayer(UDabdabaHistoryPlayerComponent& Player)
{
	UDabdabaServerBackendSubsystem* Backend = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;
	const TWeakObjectPtr<UDabdabaHistoryPlayerComponent> WeakPlayer(&Player);
	if (!Backend || Player.UserId.IsEmpty())
	{
		// Local playtest: the debrief is shown, but nothing is recorded or earned.
		HandleCompleteResult(FDabdabaRpcResult(), WeakPlayer);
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
	Backend->CallServerRpc(TEXT("srv_history_complete"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, WeakPlayer](const FDabdabaRpcResult& Result)
	{
		HandleCompleteResult(Result, WeakPlayer);
	}));
}

void ADabdabaHistoryGameMode::HandleCompleteResult(const FDabdabaRpcResult& Result, TWeakObjectPtr<UDabdabaHistoryPlayerComponent> Player)
{
	if (!Player.IsValid())
	{
		return;
	}
	const bool bRecorded = !Player->UserId.IsEmpty();
	if (!Result.bOk && bRecorded && Player->CompleteAttempts < HistMode::MaxCompleteAttempts)
	{
		// The backend keys a completion by session and user, so asking again can never reward twice.
		UE_LOG(LogDabdabaHistory, Warning, TEXT("srv_history_complete failed (%s); trying again"), *Result.Reason);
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
	FDabdabaHistoryCompletion Completion;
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
		UE_LOG(LogDabdabaHistory, Error, TEXT("Completion of %s was not recorded: %s"), *Mission->MissionId.ToString(), *Result.Reason);
		Player->ClientNotice(LOCTEXT("NotRecorded", "Your result could not be saved. Please report this."));
	}
	Player->ClientMissionCompleted(Completion);
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaHistoryCompleteObjectiveCommand(
	TEXT("Dabdaba.History.CompleteObjective"),
	TEXT("Dabdaba.History.CompleteObjective [ObjectiveId]: completes one active objective, or all of them. Server only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ADabdabaHistoryGameMode* GameMode = World ? World->GetAuthGameMode<ADabdabaHistoryGameMode>() : nullptr;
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

static FAutoConsoleCommandWithWorldAndArgs GDabdabaHistoryFailCommand(
	TEXT("Dabdaba.History.Fail"),
	TEXT("Dabdaba.History.Fail <Trigger>: raises a fail trigger, for example searched_with_contraband. Server only."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ADabdabaHistoryGameMode* GameMode = World ? World->GetAuthGameMode<ADabdabaHistoryGameMode>() : nullptr;
		if (GameMode && Args.Num() > 0)
		{
			GameMode->TriggerFail(FName(*Args[0]));
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
