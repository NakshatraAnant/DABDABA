// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaFactionComponent.h"

#include "Character/DabdabaCharacter.h"
#include "Combat/DabdabaCombatComponent.h"
#include "Core/DabdabaComponentInjection.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Jobs/DabdabaJobTypes.h"
#include "Law/AI/DabdabaPoliceDispatchSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Law/DabdabaLawTypes.h"
#include "Law/DabdabaWantedComponent.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

DABDABA_INJECT_COMPONENT(ADabdabaPlayerState, UDabdabaFactionComponent, EDabdabaInjectWhere::Server);

UDabdabaFactionComponent::UDabdabaFactionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

UDabdabaFactionComponent* UDabdabaFactionComponent::Get(const AActor* PawnOrPlayerState)
{
	if (!PawnOrPlayerState)
	{
		return nullptr;
	}
	if (const APawn* Pawn = Cast<APawn>(PawnOrPlayerState))
	{
		const ADabdabaPlayerState* PlayerState = DabdabaGameplay::GetDabdabaPlayerState(Pawn);
		return PlayerState ? PlayerState->FindComponentByClass<UDabdabaFactionComponent>() : nullptr;
	}
	return PawnOrPlayerState->FindComponentByClass<UDabdabaFactionComponent>();
}

void UDabdabaFactionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Faction and duty are public (uniforms, the police map); the radio channel only matters to the owner.
	DOREPLIFETIME(UDabdabaFactionComponent, Faction);
	DOREPLIFETIME(UDabdabaFactionComponent, Rank);
	DOREPLIFETIME(UDabdabaFactionComponent, bOnDuty);
	DOREPLIFETIME_CONDITION(UDabdabaFactionComponent, RadioChannelId, COND_OwnerOnly);
}

void UDabdabaFactionComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		RefreshFromProfile();
		// The profile arrives from srv_session_validate during login; poll briefly until it is there.
		GetWorld()->GetTimerManager().SetTimer(ProfileTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			RefreshFromProfile();
			const ADabdabaPlayerState* PlayerState = Cast<ADabdabaPlayerState>(GetOwner());
			if (PlayerState && !PlayerState->GetCharacterId().IsEmpty())
			{
				GetWorld()->GetTimerManager().ClearTimer(ProfileTimer);
			}
		}), 2.f, true);
	}
}

void UDabdabaFactionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ProfileTimer);
		if (UDabdabaLawSubsystem* Law = World->GetSubsystem<UDabdabaLawSubsystem>())
		{
			Law->UnregisterOfficer(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

APawn* UDabdabaFactionComponent::GetPawn() const
{
	const APlayerState* PlayerState = Cast<APlayerState>(GetOwner());
	APawn* Pawn = PlayerState ? PlayerState->GetPawn() : nullptr;
	// While driving, the controlled pawn is the vehicle; duty, weapons and arrests belong to the body.
	ADabdabaCharacter* Body = DabdabaGameplay::GetCharacterFrom(Pawn);
	return Body ? Body : Pawn;
}

void UDabdabaFactionComponent::RefreshFromProfile()
{
	const ADabdabaPlayerState* PlayerState = Cast<ADabdabaPlayerState>(GetOwner());
	if (!PlayerState || PlayerState->GetCharacterId().IsEmpty())
	{
		return;
	}
	const FDabdabaPlayerProfile& Profile = PlayerState->GetProfile();
	if (Profile.Faction != Faction || Profile.FactionRank != Rank)
	{
		SetMembership(Profile.Faction, Profile.FactionRank);
	}
}

void UDabdabaFactionComponent::SetMembership(EDabdabaFaction InFaction, int32 InRank)
{
	if (InFaction != Faction && bOnDuty)
	{
		// Duty ends while the old faction still counts, so a police shift closes the normal way and the weapons go back.
		ServerSetOnDuty_Implementation(false);
	}
	Faction = InFaction;
	Rank = InFaction == EDabdabaFaction::None ? 0 : FMath::Clamp(InRank, 1, 10);
	RadioChannelId = InFaction == EDabdabaFaction::None ? FString() : FString::Printf(TEXT("faction_%s"), *FactionId(InFaction));
	if (Faction == EDabdabaFaction::None)
	{
		SetOnDutyAuthority(false);
	}
}

bool UDabdabaFactionComponent::ServerSetOnDuty_Validate(bool)
{
	return true;
}

void UDabdabaFactionComponent::ServerSetOnDuty_Implementation(bool bWantOnDuty)
{
	if (bWantOnDuty == bOnDuty)
	{
		return;
	}
	APawn* Pawn = GetPawn();
	if (bWantOnDuty)
	{
		if (Faction == EDabdabaFaction::None || !Pawn)
		{
			return;
		}
		// A wanted officer cannot clock in: that would put a suspect in charge of their own case.
		if (const UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(Pawn); Wanted && Wanted->GetFirLevel() > 0)
		{
			DabdabaGameplay::Notify(Pawn, TEXT("Faction"), NSLOCTEXT("DabdabaLaw", "DutyRefusedTitle", "Duty"),
				NSLOCTEXT("DabdabaLaw", "DutyRefusedWanted", "You cannot go on duty while you have an open FIR."));
			return;
		}
		if (Faction == EDabdabaFaction::Police)
		{
			// Police duty is the police_constable shift: the job subsystem checks the gates and starts salary timing.
			UDabdabaJobSubsystem* Jobs = GetWorld()->GetSubsystem<UDabdabaJobSubsystem>();
			ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(Pawn);
			FText Reason;
			if (!Jobs || !Character || !Jobs->StartShift(Character, DabdabaJobIds::Police, Reason))
			{
				DabdabaGameplay::Notify(Pawn, TEXT("Faction"), NSLOCTEXT("DabdabaLaw", "DutyRefusedTitle", "Duty"), Reason);
				return;
			}
			return; // StartShift calls SetOnDutyAuthority(true) through the police job.
		}
		SetOnDutyAuthority(true);
		return;
	}
	if (Faction == EDabdabaFaction::Police)
	{
		ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(Pawn);
		UDabdabaJobSubsystem* Jobs = GetWorld()->GetSubsystem<UDabdabaJobSubsystem>();
		if (Jobs && Character && Jobs->GetActiveJob(Character) == DabdabaJobIds::Police)
		{
			Jobs->EndShift(Character); // ends duty through the police job
			return;
		}
	}
	SetOnDutyAuthority(false);
}

void UDabdabaFactionComponent::SetOnDutyAuthority(bool bNewOnDuty)
{
	if (bOnDuty == bNewOnDuty)
	{
		return;
	}
	bOnDuty = bNewOnDuty;
	UpdateRegistration();
	if (Faction == EDabdabaFaction::Police)
	{
		if (UDabdabaCombatComponent* Combat = GetPawn() ? GetPawn()->FindComponentByClass<UDabdabaCombatComponent>() : nullptr)
		{
			Combat->SetPoliceLoadout(bOnDuty, Rank);
		}
	}
	// Nakama keeps the roster too: faction leaders see who is on duty.
	const ADabdabaPlayerState* PlayerState = Cast<ADabdabaPlayerState>(GetOwner());
	if (PlayerState && !PlayerState->GetCharacterId().IsEmpty())
	{
		TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(PlayerState->GetCharacterId());
		Payload->SetBoolField(TEXT("on_duty"), bOnDuty);
		DabdabaGameplay::CallServerRpc(this, TEXT("srv_faction_duty"), Payload, FDabdabaRpcComplete::CreateLambda([](const FDabdabaRpcResult& Result)
		{
			UE_CLOG(!Result.bOk, LogDabdabaLaw, Warning, TEXT("srv_faction_duty failed: %s"), *Result.Reason);
		}));
	}
	OnDutyChanged.Broadcast(bOnDuty);
}

bool UDabdabaFactionComponent::ServerCallSpecialUnit_Validate(APawn*)
{
	return true;
}

void UDabdabaFactionComponent::ServerCallSpecialUnit_Implementation(APawn* Suspect)
{
	APawn* Caller = GetPawn();
	UDabdabaPoliceDispatchSubsystem* Dispatch = GetWorld()->GetSubsystem<UDabdabaPoliceDispatchSubsystem>();
	if (!Caller || !Dispatch)
	{
		return;
	}
	FText Reason;
	Dispatch->CallSpecialUnit(this, DabdabaGameplay::GetCharacterFrom(Suspect), Reason);
	DabdabaGameplay::Notify(Caller, TEXT("Police"), NSLOCTEXT("DabdabaLaw", "SpecialUnitTitle", "Special unit"), Reason);
}

void UDabdabaFactionComponent::UpdateRegistration()
{
	if (UDabdabaLawSubsystem* Law = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaLawSubsystem>() : nullptr)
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

void UDabdabaFactionComponent::OnRep_OnDuty()
{
	OnDutyChanged.Broadcast(bOnDuty);
}

int32 UDabdabaFactionComponent::GetSeatLimit(EDabdabaFaction InFaction)
{
	switch (InFaction)
	{
	case EDabdabaFaction::Police: return 20;
	case EDabdabaFaction::BichhooCompany:
	case EDabdabaFaction::LaalTopi:
	case EDabdabaFaction::SonaSyndicate: return 15;
	case EDabdabaFaction::Medics: return 10;
	case EDabdabaFaction::CityHall: return 6;
	case EDabdabaFaction::Media: return 8;
	default: return 0;
	}
}

FString UDabdabaFactionComponent::FactionId(EDabdabaFaction InFaction)
{
	switch (InFaction)
	{
	case EDabdabaFaction::Police: return TEXT("police");
	case EDabdabaFaction::BichhooCompany: return TEXT("bichhoo_company");
	case EDabdabaFaction::LaalTopi: return TEXT("laal_topi");
	case EDabdabaFaction::SonaSyndicate: return TEXT("sona_syndicate");
	case EDabdabaFaction::Medics: return TEXT("medics");
	case EDabdabaFaction::CityHall: return TEXT("city_hall");
	case EDabdabaFaction::Media: return TEXT("media");
	default: return FString();
	}
}

bool UDabdabaFactionComponent::IsGangFaction(EDabdabaFaction InFaction)
{
	return InFaction == EDabdabaFaction::BichhooCompany || InFaction == EDabdabaFaction::LaalTopi || InFaction == EDabdabaFaction::SonaSyndicate;
}

bool UDabdabaFactionComponent::AreRivals(EDabdabaFaction A, EDabdabaFaction B)
{
	if (A == EDabdabaFaction::None || B == EDabdabaFaction::None || A == B)
	{
		return false;
	}
	if ((A == EDabdabaFaction::Police && IsGangFaction(B)) || (B == EDabdabaFaction::Police && IsGangFaction(A)))
	{
		return true;
	}
	return IsGangFaction(A) && IsGangFaction(B);
}
