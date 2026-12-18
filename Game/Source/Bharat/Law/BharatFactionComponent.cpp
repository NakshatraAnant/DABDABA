// Copyright [Working title]. All rights reserved.

#include "Law/BharatFactionComponent.h"

#include "Character/BharatCharacter.h"
#include "Combat/BharatCombatComponent.h"
#include "Core/BharatComponentInjection.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Jobs/BharatJobTypes.h"
#include "Law/AI/BharatPoliceDispatchSubsystem.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatLawSubsystem.h"
#include "Law/BharatLawTypes.h"
#include "Law/BharatWantedComponent.h"
#include "Net/BharatPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

BHARAT_INJECT_COMPONENT(ABharatPlayerState, UBharatFactionComponent, EBharatInjectWhere::Server);

UBharatFactionComponent::UBharatFactionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

UBharatFactionComponent* UBharatFactionComponent::Get(const AActor* PawnOrPlayerState)
{
	if (!PawnOrPlayerState)
	{
		return nullptr;
	}
	if (const APawn* Pawn = Cast<APawn>(PawnOrPlayerState))
	{
		const ABharatPlayerState* PlayerState = BharatGameplay::GetBharatPlayerState(Pawn);
		return PlayerState ? PlayerState->FindComponentByClass<UBharatFactionComponent>() : nullptr;
	}
	return PawnOrPlayerState->FindComponentByClass<UBharatFactionComponent>();
}

void UBharatFactionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Faction and duty are public (uniforms, the police map); the radio channel only matters to the owner.
	DOREPLIFETIME(UBharatFactionComponent, Faction);
	DOREPLIFETIME(UBharatFactionComponent, Rank);
	DOREPLIFETIME(UBharatFactionComponent, bOnDuty);
	DOREPLIFETIME_CONDITION(UBharatFactionComponent, RadioChannelId, COND_OwnerOnly);
}

void UBharatFactionComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		RefreshFromProfile();
		// The profile arrives from srv_session_validate during login; poll briefly until it is there.
		GetWorld()->GetTimerManager().SetTimer(ProfileTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			RefreshFromProfile();
			const ABharatPlayerState* PlayerState = Cast<ABharatPlayerState>(GetOwner());
			if (PlayerState && !PlayerState->GetCharacterId().IsEmpty())
			{
				GetWorld()->GetTimerManager().ClearTimer(ProfileTimer);
			}
		}), 2.f, true);
	}
}

void UBharatFactionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ProfileTimer);
		if (UBharatLawSubsystem* Law = World->GetSubsystem<UBharatLawSubsystem>())
		{
			Law->UnregisterOfficer(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

APawn* UBharatFactionComponent::GetPawn() const
{
	const APlayerState* PlayerState = Cast<APlayerState>(GetOwner());
	APawn* Pawn = PlayerState ? PlayerState->GetPawn() : nullptr;
	// While driving, the controlled pawn is the vehicle; duty, weapons and arrests belong to the body.
	ABharatCharacter* Body = BharatGameplay::GetCharacterFrom(Pawn);
	return Body ? Body : Pawn;
}

void UBharatFactionComponent::RefreshFromProfile()
{
	const ABharatPlayerState* PlayerState = Cast<ABharatPlayerState>(GetOwner());
	if (!PlayerState || PlayerState->GetCharacterId().IsEmpty())
	{
		return;
	}
	const FBharatPlayerProfile& Profile = PlayerState->GetProfile();
	if (Profile.Faction != Faction || Profile.FactionRank != Rank)
	{
		SetMembership(Profile.Faction, Profile.FactionRank);
	}
}

void UBharatFactionComponent::SetMembership(EBharatFaction InFaction, int32 InRank)
{
	Faction = InFaction;
	Rank = InFaction == EBharatFaction::None ? 0 : FMath::Clamp(InRank, 1, 10);
	RadioChannelId = InFaction == EBharatFaction::None ? FString() : FString::Printf(TEXT("faction_%s"), *FactionId(InFaction));
	if (Faction == EBharatFaction::None && bOnDuty)
	{
		SetOnDutyAuthority(false);
	}
}

bool UBharatFactionComponent::ServerSetOnDuty_Validate(bool)
{
	return true;
}

void UBharatFactionComponent::ServerSetOnDuty_Implementation(bool bWantOnDuty)
{
	if (bWantOnDuty == bOnDuty)
	{
		return;
	}
	APawn* Pawn = GetPawn();
	if (bWantOnDuty)
	{
		if (Faction == EBharatFaction::None || !Pawn)
		{
			return;
		}
		// A wanted officer cannot clock in: that would put a suspect in charge of their own case.
		if (const UBharatWantedComponent* Wanted = UBharatWantedComponent::Get(Pawn); Wanted && Wanted->GetFirLevel() > 0)
		{
			BharatGameplay::Notify(Pawn, TEXT("Faction"), NSLOCTEXT("BharatLaw", "DutyRefusedTitle", "Duty"),
				NSLOCTEXT("BharatLaw", "DutyRefusedWanted", "You cannot go on duty while you have an open FIR."));
			return;
		}
		if (Faction == EBharatFaction::Police)
		{
			// Police duty is the police_constable shift: the job subsystem checks the gates and starts salary timing.
			UBharatJobSubsystem* Jobs = GetWorld()->GetSubsystem<UBharatJobSubsystem>();
			ABharatCharacter* Character = Cast<ABharatCharacter>(Pawn);
			FText Reason;
			if (!Jobs || !Character || !Jobs->StartShift(Character, BharatJobIds::Police, Reason))
			{
				BharatGameplay::Notify(Pawn, TEXT("Faction"), NSLOCTEXT("BharatLaw", "DutyRefusedTitle", "Duty"), Reason);
				return;
			}
			return; // StartShift calls SetOnDutyAuthority(true) through the police job.
		}
		SetOnDutyAuthority(true);
		return;
	}
	if (Faction == EBharatFaction::Police)
	{
		ABharatCharacter* Character = Cast<ABharatCharacter>(Pawn);
		UBharatJobSubsystem* Jobs = GetWorld()->GetSubsystem<UBharatJobSubsystem>();
		if (Jobs && Character && Jobs->GetActiveJob(Character) == BharatJobIds::Police)
		{
			Jobs->EndShift(Character); // ends duty through the police job
			return;
		}
	}
	SetOnDutyAuthority(false);
}

void UBharatFactionComponent::SetOnDutyAuthority(bool bNewOnDuty)
{
	if (bOnDuty == bNewOnDuty)
	{
		return;
	}
	bOnDuty = bNewOnDuty;
	UpdateRegistration();
	if (Faction == EBharatFaction::Police)
	{
		if (UBharatCombatComponent* Combat = GetPawn() ? GetPawn()->FindComponentByClass<UBharatCombatComponent>() : nullptr)
		{
			Combat->SetPoliceLoadout(bOnDuty, Rank);
		}
	}
	// Nakama keeps the roster too: faction leaders see who is on duty.
	const ABharatPlayerState* PlayerState = Cast<ABharatPlayerState>(GetOwner());
	if (PlayerState && !PlayerState->GetCharacterId().IsEmpty())
	{
		TSharedRef<FJsonObject> Payload = BharatGameplay::CharacterPayload(PlayerState->GetCharacterId());
		Payload->SetBoolField(TEXT("on_duty"), bOnDuty);
		BharatGameplay::CallServerRpc(this, TEXT("srv_faction_duty"), Payload, FBharatRpcComplete::CreateLambda([](const FBharatRpcResult& Result)
		{
			UE_CLOG(!Result.bOk, LogBharatLaw, Warning, TEXT("srv_faction_duty failed: %s"), *Result.Reason);
		}));
	}
	OnDutyChanged.Broadcast(bOnDuty);
}

bool UBharatFactionComponent::ServerCallSpecialUnit_Validate(APawn*)
{
	return true;
}

void UBharatFactionComponent::ServerCallSpecialUnit_Implementation(APawn* Suspect)
{
	APawn* Caller = GetPawn();
	UBharatPoliceDispatchSubsystem* Dispatch = GetWorld()->GetSubsystem<UBharatPoliceDispatchSubsystem>();
	if (!Caller || !Dispatch)
	{
		return;
	}
	FText Reason;
	Dispatch->CallSpecialUnit(this, BharatGameplay::GetCharacterFrom(Suspect), Reason);
	BharatGameplay::Notify(Caller, TEXT("Police"), NSLOCTEXT("BharatLaw", "SpecialUnitTitle", "Special unit"), Reason);
}

void UBharatFactionComponent::UpdateRegistration()
{
	if (UBharatLawSubsystem* Law = GetWorld() ? GetWorld()->GetSubsystem<UBharatLawSubsystem>() : nullptr)
	{
		if (IsPoliceOnDuty())
		{
			Law->RegisterOfficer(this);
		}
		else
		{
			Law->UnregisterOfficer(this);
		}
	}
}

void UBharatFactionComponent::OnRep_OnDuty()
{
	OnDutyChanged.Broadcast(bOnDuty);
}

int32 UBharatFactionComponent::GetSeatLimit(EBharatFaction InFaction)
{
	switch (InFaction)
	{
	case EBharatFaction::Police: return 20;
	case EBharatFaction::BichhooCompany:
	case EBharatFaction::LaalTopi:
	case EBharatFaction::SonaSyndicate: return 15;
	case EBharatFaction::Medics: return 10;
	case EBharatFaction::CityHall: return 6;
	case EBharatFaction::Media: return 8;
	default: return 0;
	}
}

FString UBharatFactionComponent::FactionId(EBharatFaction InFaction)
{
	switch (InFaction)
	{
	case EBharatFaction::Police: return TEXT("police");
	case EBharatFaction::BichhooCompany: return TEXT("bichhoo_company");
	case EBharatFaction::LaalTopi: return TEXT("laal_topi");
	case EBharatFaction::SonaSyndicate: return TEXT("sona_syndicate");
	case EBharatFaction::Medics: return TEXT("medics");
	case EBharatFaction::CityHall: return TEXT("city_hall");
	case EBharatFaction::Media: return TEXT("media");
	default: return FString();
	}
}

bool UBharatFactionComponent::IsGangFaction(EBharatFaction InFaction)
{
	return InFaction == EBharatFaction::BichhooCompany || InFaction == EBharatFaction::LaalTopi || InFaction == EBharatFaction::SonaSyndicate;
}

bool UBharatFactionComponent::AreRivals(EBharatFaction A, EBharatFaction B)
{
	if (A == EBharatFaction::None || B == EBharatFaction::None || A == B)
	{
		return false;
	}
	if ((A == EBharatFaction::Police && IsGangFaction(B)) || (B == EBharatFaction::Police && IsGangFaction(A)))
	{
		return true;
	}
	return IsGangFaction(A) && IsGangFaction(B);
}
