// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaLawSubsystem.h"

#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaProgressionComponent.h"
#include "Combat/DabdabaCombatComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "History/DabdabaHistorySubsystem.h"
#include "Law/DabdabaEvidenceSubsystem.h"
#include "Law/DabdabaFactionComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaSafeZoneVolume.h"
#include "Law/DabdabaWantedComponent.h"
#include "Net/DabdabaPlayerState.h"
#include "Story/DabdabaStoryDirector.h"

#define LOCTEXT_NAMESPACE "DabdabaLaw"

bool UDabdabaLawSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

int32 UDabdabaLawSubsystem::GetMaxFirLevel() const
{
	return FDabdabaTuning::MaxFirLevel(this);
}

void UDabdabaLawSubsystem::ReportCrime(APawn* Offender, FName CrimeId, const FVector& Location, AActor* Victim)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client || !IsValid(Offender) || !IsCityLawActive())
	{
		return;
	}
	const FDabdabaCrimeRow* Crime = DabdabaLaw::FindCrime(this, CrimeId);
	if (!Crime)
	{
		UE_LOG(LogDabdabaLaw, Warning, TEXT("ReportCrime: unknown crime %s"), *CrimeId.ToString());
		return;
	}
	UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(Offender);
	if (!Wanted)
	{
		// NPC offenders (ambient thieves) have no FIR; the crime still counts for listeners.
		OnCrimeReported.Broadcast(Offender, CrimeId, Location, Victim);
		return;
	}

	const int32 NewLevel = Wanted->ApplyCrime(CrimeId, Crime->FirLevel);
	UE_LOG(LogDabdabaLaw, Log, TEXT("Crime %s by %s -> FIR %d"), *CrimeId.ToString(), *GetNameSafe(Offender), NewLevel);

	if (UDabdabaEvidenceSubsystem* Evidence = World->GetSubsystem<UDabdabaEvidenceSubsystem>())
	{
		Evidence->OpenCase(Offender, CrimeId, Location, Victim);
	}
	if (Crime->StreetRep != 0 || Crime->CivicRep != 0)
	{
		ApplyReputation(Offender, Crime->StreetRep, Crime->CivicRep, CrimeId);
		// The backend applies the same deltas from the Crimes table, so reputation survives a server restart.
		SendHeatEvent(Offender, TEXT("crime"), CrimeId.ToString());
	}
	AlertPolice(Offender, NewLevel, CrimeId, Location);
	OnCrimeReported.Broadcast(Offender, CrimeId, Location, Victim);
}

int32 UDabdabaLawSubsystem::GetFirLevel(const APawn* Pawn) const
{
	const UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(Pawn);
	return Wanted ? Wanted->GetFirLevel() : 0;
}

ADabdabaSafeZoneVolume* UDabdabaLawSubsystem::FindSafeZone(const FVector& Location) const
{
	for (const TWeakObjectPtr<ADabdabaSafeZoneVolume>& Zone : SafeZones)
	{
		if (Zone.IsValid() && Zone->EncompassesPoint(Location))
		{
			return Zone.Get();
		}
	}
	return nullptr;
}

bool UDabdabaLawSubsystem::IsInSafeZone(const FVector& Location) const
{
	return FindSafeZone(Location) != nullptr;
}

bool UDabdabaLawSubsystem::CanPlayerHarm(const APawn* Attacker, const APawn* Victim) const
{
	if (!Victim)
	{
		return false;
	}
	dabdaba::rules::FHarmFacts Facts;
	// Asked first and for every hit: in a flashback only armies may be hurt, and civilians never are, in any world.
	const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	Facts.bHistoryPolicyAllows = !History || History->IsDamageAllowed(Attacker, Victim);
	Facts.bVictimCanBeDamaged = Victim->CanBeDamaged();
	if (Attacker == Victim)
	{
		return Facts.bHistoryPolicyAllows && Facts.bVictimCanBeDamaged;
	}
	// Someone still in the prologue is alone in the story: no other player can reach them, and they reach no one.
	if (UDabdabaStoryDirector::AreApart(DabdabaGameplay::GetDabdabaPlayerState(Attacker), DabdabaGameplay::GetDabdabaPlayerState(Victim)))
	{
		return false;
	}
	// A null attacker (the shooter left while the bullet flew, a fire nobody owns) still respects the victim's protections.
	Facts.bInSafeZone = IsInSafeZone(Victim->GetActorLocation()) || (Attacker && IsInSafeZone(Attacker->GetActorLocation()));
	Facts.bVictimIsPlayer = DabdabaGameplay::IsPlayerPawn(Victim);
	Facts.bVictimNewPlayerProtected = DabdabaGameplay::IsNewPlayerProtected(Victim);
	const UDabdabaWantedComponent* VictimWanted = UDabdabaWantedComponent::Get(Victim);
	const float Window = FDabdabaTuning::Get(this, TEXT("law.rp_context_window_s"));
	Facts.bVictimEngaged = VictimWanted && VictimWanted->HasEngaged(Window);
	return dabdaba::rules::CanHarm(Facts);
}

bool UDabdabaLawSubsystem::DealDamage(APawn* Attacker, ADabdabaCharacter* Victim, const FDabdabaDamageEvent& Event)
{
	if (!IsValid(Victim) || Victim->IsDowned() || !CanPlayerHarm(Attacker, Victim))
	{
		return false;
	}
	Victim->ApplyBodyDamage(Event);
	if (Victim->IsDowned() && !DabdabaGameplay::IsPlayerPawn(Victim))
	{
		if (UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this))
		{
			History->ReportEnemyDefeated(Victim);
		}
	}
	return true;
}

bool UDabdabaLawSubsystem::IsCityLawActive() const
{
	// A flashback battle is not a crime scene: no FIR, no random-killing report, no police.
	const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	return !History || !History->GetActiveMission();
}

void UDabdabaLawSubsystem::HandlePlayerDowned(APawn* Killer, APawn* Victim)
{
	if (!IsCityLawActive() || !IsValid(Killer) || !IsValid(Victim) || Killer == Victim || !DabdabaGameplay::IsPlayerPawn(Killer) || !DabdabaGameplay::IsPlayerPawn(Victim))
	{
		return;
	}
	const float Window = FDabdabaTuning::Get(this, TEXT("law.rp_context_window_s"));
	const UDabdabaWantedComponent* VictimWanted = UDabdabaWantedComponent::Get(Victim);
	const UDabdabaWantedComponent* KillerWanted = UDabdabaWantedComponent::Get(Killer);
	const UDabdabaFactionComponent* KillerFaction = UDabdabaFactionComponent::Get(Killer);
	const UDabdabaFactionComponent* VictimFaction = UDabdabaFactionComponent::Get(Victim);
	const UDabdabaCombatComponent* VictimCombat = Victim->FindComponentByClass<UDabdabaCombatComponent>();

	dabdaba::rules::FKillContext Context;
	Context.bVictimAttackedKiller = KillerWanted && KillerWanted->WasAttackedBy(Victim, Window);
	Context.bVictimHadWeaponDrawn = VictimCombat && VictimCombat->HasFirearmDrawn();
	Context.bLawfulPoliceForce = KillerFaction && KillerFaction->IsPoliceOnDuty() && VictimWanted && VictimWanted->GetFirLevel() >= 2;
	// A wanted player and the officer chasing them share a scene even when the officer is the one downed.
	Context.bSharedCrimeScene = (VictimFaction && VictimFaction->IsPoliceOnDuty() && KillerWanted && KillerWanted->GetFirLevel() > 0)
		|| (KillerFaction && KillerFaction->IsPoliceOnDuty() && VictimWanted && VictimWanted->GetFirLevel() > 0);
	Context.bRecentInteraction = (KillerWanted && KillerWanted->HadInteractionWith(Victim, Window)) || (VictimWanted && VictimWanted->HadInteractionWith(Killer, Window));

	if (dabdaba::rules::HasRoleplayContext(Context))
	{
		return;
	}
	const FDabdabaLawRulesRow& Rules = DabdabaLaw::GetLawRules(this);
	UE_LOG(LogDabdabaLaw, Warning, TEXT("Random killing: %s downed %s with no roleplay context"), *DabdabaGameplay::GetCharacterId(Killer), *DabdabaGameplay::GetCharacterId(Victim));
	ApplyReputation(Killer, Rules.RandomKillingStreetRepPenalty, 0, TEXT("random_killing"));
	if (Rules.bRandomKillingAutoFlagModeration)
	{
		SendHeatEvent(Killer, TEXT("random_killing"), DabdabaGameplay::GetCharacterId(Victim));
	}
	DabdabaGameplay::Notify(Killer, TEXT("Messages"), LOCTEXT("RandomKillTitle", "Roleplay code"),
		LOCTEXT("RandomKillBody", "Killing without a roleplay reason costs street rep and is sent to the moderators."));
}

void UDabdabaLawSubsystem::ApplyReputation(APawn* Pawn, int32 StreetDelta, int32 CivicDelta, FName Reason)
{
	// The live value lives in WS-D's progression component; srv_heat_event makes the same change in the database.
	if (UDabdabaProgressionComponent* Progression = DabdabaGameplay::GetProgression(Pawn))
	{
		if (StreetDelta != 0)
		{
			Progression->AddReputation(EDabdabaReputationAxis::Street, StreetDelta);
		}
		if (CivicDelta != 0)
		{
			Progression->AddReputation(EDabdabaReputationAxis::Civic, CivicDelta);
		}
	}
	OnReputationDelta.Broadcast(Pawn, StreetDelta, CivicDelta, Reason);
}

void UDabdabaLawSubsystem::SendHeatEvent(APawn* Pawn, const FString& Kind, const FString& Detail) const
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Pawn);
	if (CharacterId.IsEmpty())
	{
		return;
	}
	TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(CharacterId);
	Payload->SetStringField(TEXT("kind"), Kind);
	if (Kind == TEXT("crime"))
	{
		Payload->SetStringField(TEXT("crime_id"), Detail);
		// Player kills without context are flagged once, by the separate random_killing event; a crime on its own
		// (an NPC victim, a lawful duel) must not put the player in the moderation queue a second time.
		Payload->SetBoolField(TEXT("rp_context"), true);
	}
	else if (!Detail.IsEmpty())
	{
		Payload->SetStringField(TEXT("ref"), Detail);
	}
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_heat_event"), Payload, FDabdabaRpcComplete::CreateLambda([Kind](const FDabdabaRpcResult& Result)
	{
		if (!Result.bOk)
		{
			UE_LOG(LogDabdabaLaw, Warning, TEXT("srv_heat_event %s failed: %s"), *Kind, *Result.Reason);
		}
	}));
}

void UDabdabaLawSubsystem::AlertPolice(APawn* Offender, int32 Level, FName CrimeId, const FVector& Location) const
{
	const dabdaba::rules::FFirLevelTable Table = DabdabaLaw::BuildFirTable(this);
	const dabdaba::rules::FFirLevelRule* Rule = dabdaba::rules::FindFirLevel(Table, Level);
	if (!Rule || !Rule->bNotifyPlayerPolice)
	{
		return;
	}
	const ADabdabaPlayerState* OffenderState = DabdabaGameplay::GetDabdabaPlayerState(Offender);
	const FText Suspect = OffenderState ? OffenderState->GetPublicName() : LOCTEXT("UnknownSuspect", "Unknown suspect");
	const FText Title = Rule->bServerWideAlert ? LOCTEXT("ServerAlert", "Server-wide alert") : FText::Format(LOCTEXT("FirTitle", "FIR level {0}"), Level);
	const FText Body = FText::Format(LOCTEXT("FirBody", "{0}: {1}. Last seen at the marked spot."), Suspect, FText::FromName(CrimeId));
	for (APawn* Officer : GetOnDutyPoliceOfficers())
	{
		if (Officer == Offender)
		{
			continue;
		}
		// Level 4 goes to the special unit (rank 6+) first; everyone on duty still hears it on the radio.
		DabdabaGameplay::Notify(Officer, TEXT("Police"), Title, Body);
	}
	if (Rule->bServerWideAlert)
	{
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (APlayerController* Controller = It->Get())
			{
				DabdabaGameplay::Notify(Controller->GetPawn(), TEXT("News"), Title, Body);
			}
		}
	}
	UE_LOG(LogDabdabaLaw, Verbose, TEXT("Police alerted for FIR %d at %s"), Level, *Location.ToString());
}

int32 UDabdabaLawSubsystem::GetOnDutyPoliceCount() const
{
	return GetOnDutyPoliceOfficers().Num();
}

TArray<APawn*> UDabdabaLawSubsystem::GetOnDutyPoliceOfficers() const
{
	TArray<APawn*> Out;
	for (const TWeakObjectPtr<UDabdabaFactionComponent>& Officer : Officers)
	{
		if (Officer.IsValid() && Officer->IsPoliceOnDuty())
		{
			if (APawn* Pawn = Officer->GetPawn())
			{
				Out.Add(Pawn);
			}
		}
	}
	return Out;
}

TArray<APawn*> UDabdabaLawSubsystem::GetAllPolicePawns() const
{
	TArray<APawn*> Out = GetOnDutyPoliceOfficers();
	for (const TWeakObjectPtr<APawn>& Npc : NpcPolice)
	{
		if (Npc.IsValid())
		{
			Out.Add(Npc.Get());
		}
	}
	return Out;
}

void UDabdabaLawSubsystem::RegisterSafeZone(ADabdabaSafeZoneVolume* Zone)
{
	SafeZones.AddUnique(Zone);
}

void UDabdabaLawSubsystem::UnregisterSafeZone(ADabdabaSafeZoneVolume* Zone)
{
	SafeZones.Remove(Zone);
}

void UDabdabaLawSubsystem::RegisterOfficer(UDabdabaFactionComponent* Faction)
{
	Officers.AddUnique(Faction);
}

void UDabdabaLawSubsystem::UnregisterOfficer(UDabdabaFactionComponent* Faction)
{
	Officers.Remove(Faction);
}

void UDabdabaLawSubsystem::RegisterNpcPolice(APawn* Pawn)
{
	NpcPolice.AddUnique(Pawn);
}

void UDabdabaLawSubsystem::UnregisterNpcPolice(APawn* Pawn)
{
	NpcPolice.Remove(Pawn);
}

void UDabdabaLawSubsystem::NotifyFirLevelChanged(APawn* Pawn, int32 NewLevel, int32 OldLevel)
{
	UE_LOG(LogDabdabaLaw, Log, TEXT("%s FIR %d -> %d"), *GetNameSafe(Pawn), OldLevel, NewLevel);
	OnFirLevelChanged.Broadcast(Pawn, NewLevel);
}

#if DABDABA_WITH_DEBUG_COMMANDS
static APawn* DabdabaDebugLocalPawn(UWorld* World)
{
	// Works in PIE and listen servers: the first player's pawn on the authority side.
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* Controller = It->Get())
		{
			if (APawn* Pawn = Controller->GetPawn())
			{
				return Pawn;
			}
		}
	}
	return nullptr;
}

static FAutoConsoleCommandWithWorldAndArgs GDabdabaLawCrimeCommand(
	TEXT("Dabdaba.Law.Crime"),
	TEXT("Dabdaba.Law.Crime <crime_id>: reports a crime by the first player at their location (server)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UDabdabaLawSubsystem* Law = World ? World->GetSubsystem<UDabdabaLawSubsystem>() : nullptr;
		APawn* Pawn = World ? DabdabaDebugLocalPawn(World) : nullptr;
		if (Law && Pawn && Args.Num() > 0)
		{
			Law->ReportCrime(Pawn, FName(*Args[0]), Pawn->GetActorLocation());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GDabdabaLawSetFirCommand(
	TEXT("Dabdaba.Law.SetFir"),
	TEXT("Dabdaba.Law.SetFir <level>: sets the first player's FIR level directly (server, capped by law.max_fir_level)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APawn* Pawn = World ? DabdabaDebugLocalPawn(World) : nullptr;
		if (UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(Pawn); Wanted && Args.Num() > 0)
		{
			Wanted->DebugSetLevel(FCString::Atoi(*Args[0]));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GDabdabaLawStatusCommand(
	TEXT("Dabdaba.Law.Status"),
	TEXT("Prints FIR levels, on-duty police and the FIR cap."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		UDabdabaLawSubsystem* Law = World ? World->GetSubsystem<UDabdabaLawSubsystem>() : nullptr;
		if (!Law)
		{
			return;
		}
		UE_LOG(LogDabdabaLaw, Display, TEXT("FIR cap %d, on-duty police %d, police pawns %d"), Law->GetMaxFirLevel(), Law->GetOnDutyPoliceCount(), Law->GetAllPolicePawns().Num());
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (APawn* Pawn = It->Get() ? It->Get()->GetPawn() : nullptr)
			{
				UE_LOG(LogDabdabaLaw, Display, TEXT("  %s: FIR %d, in safe zone %d"), *GetNameSafe(Pawn), Law->GetFirLevel(Pawn), Law->IsInSafeZone(Pawn->GetActorLocation()) ? 1 : 0);
			}
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
