// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaArrestComponent.h"

#include "Animation/DabdabaActionAnimComponent.h"
#include "Character/DabdabaCharacter.h"
#include "Combat/DabdabaCombatComponent.h"
#include "Core/DabdabaComponentInjection.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Law/DabdabaEvidenceActor.h"
#include "Law/DabdabaEvidenceSubsystem.h"
#include "Law/DabdabaFactionComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaJailSubsystem.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Law/DabdabaWantedComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "DabdabaArrest"

DABDABA_INJECT_COMPONENT(ADabdabaCharacter, UDabdabaArrestComponent, EDabdabaInjectWhere::Server);

UDabdabaArrestComponent::UDabdabaArrestComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

UDabdabaArrestComponent* UDabdabaArrestComponent::Get(const AActor* Actor)
{
	return Actor ? Actor->FindComponentByClass<UDabdabaArrestComponent>() : nullptr;
}

void UDabdabaArrestComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaArrestComponent, bCuffed);
	DOREPLIFETIME(UDabdabaArrestComponent, bHandsUp);
	DOREPLIFETIME(UDabdabaArrestComponent, EscortedBy);
	DOREPLIFETIME_CONDITION(UDabdabaArrestComponent, JailReleaseUnix, COND_OwnerOnly);
}

void UDabdabaArrestComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CuffTimer);
	}
	Super::EndPlay(EndPlayReason);
}

bool UDabdabaArrestComponent::IsWithinReach(const AActor* A, const AActor* B, float RangeCm)
{
	return A && B && FVector::DistSquared(A->GetActorLocation(), B->GetActorLocation()) <= FMath::Square(RangeCm);
}

bool UDabdabaArrestComponent::IsActingOfficer() const
{
	if (bNpcPolice)
	{
		return true;
	}
	const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(GetOwner());
	return Faction && Faction->IsPoliceOnDuty();
}

EDabdabaArrestBlock UDabdabaArrestComponent::CanArrest(const APawn* Target) const
{
	if (!IsActingOfficer())
	{
		return EDabdabaArrestBlock::NotPolice;
	}
	if (!IsValid(Target) || Target == GetOwner())
	{
		return EDabdabaArrestBlock::NoTarget;
	}
	if (bCuffed)
	{
		return EDabdabaArrestBlock::Busy;
	}
	if (!IsWithinReach(GetOwner(), Target, FDabdabaTuning::Get(this, TEXT("law.cuff_range_cm"))))
	{
		return EDabdabaArrestBlock::OutOfRange;
	}
	const UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(Target);
	const UDabdabaEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UDabdabaEvidenceSubsystem>();
	FDabdabaWarrant Warrant;
	const bool bHasWarrant = Evidence && Evidence->FindWarrant(DabdabaGameplay::GetCharacterId(Target), Warrant);
	if ((!Wanted || Wanted->GetFirLevel() <= 0) && !bHasWarrant)
	{
		return EDabdabaArrestBlock::NotWanted;
	}
	return EDabdabaArrestBlock::None;
}

FText UDabdabaArrestComponent::BlockText(EDabdabaArrestBlock Block)
{
	switch (Block)
	{
	case EDabdabaArrestBlock::NotPolice: return LOCTEXT("NotPolice", "Only on-duty police can do that.");
	case EDabdabaArrestBlock::NoTarget: return LOCTEXT("NoTarget", "Nobody to arrest.");
	case EDabdabaArrestBlock::OutOfRange: return LOCTEXT("OutOfRange", "Get closer.");
	case EDabdabaArrestBlock::NotWanted: return LOCTEXT("NotWanted", "No FIR and no warrant: you cannot arrest them.");
	case EDabdabaArrestBlock::AlreadyCuffed: return LOCTEXT("AlreadyCuffed", "Already in cuffs.");
	case EDabdabaArrestBlock::NotCuffed: return LOCTEXT("NotCuffed", "Cuff them first.");
	case EDabdabaArrestBlock::NotAtLockup: return LOCTEXT("NotAtLockup", "Bring them to the lock-up to book them.");
	case EDabdabaArrestBlock::Busy: return LOCTEXT("Busy", "You cannot do that now.");
	case EDabdabaArrestBlock::NotCompliant: return LOCTEXT("NotCompliant", "They must have their hands up, be cuffed or be down.");
	default: return FText::GetEmpty();
	}
}

void UDabdabaArrestComponent::Tell(const FText& Message) const
{
	DabdabaGameplay::Notify(GetOwner(), TEXT("Police"), LOCTEXT("ArrestTitle", "Arrest"), Message);
}

EDabdabaArrestBlock UDabdabaArrestComponent::AuthorityStartCuff(APawn* Target)
{
	EDabdabaArrestBlock Block = CanArrest(Target);
	UDabdabaArrestComponent* TargetArrest = Get(Target);
	if (Block == EDabdabaArrestBlock::None && (!TargetArrest || TargetArrest->IsCuffed()))
	{
		Block = TargetArrest ? EDabdabaArrestBlock::AlreadyCuffed : EDabdabaArrestBlock::NoTarget;
	}
	if (Block == EDabdabaArrestBlock::None && GetWorld()->GetTimerManager().IsTimerActive(CuffTimer))
	{
		Block = EDabdabaArrestBlock::Busy;
	}
	if (Block != EDabdabaArrestBlock::None)
	{
		return Block;
	}
	CuffTarget = Target;
	GetWorld()->GetTimerManager().SetTimer(CuffTimer, FTimerDelegate::CreateUObject(this, &UDabdabaArrestComponent::FinishCuff), FDabdabaTuning::Get(this, TEXT("law.cuff_seconds")), false);
	DabdabaGameplay::Notify(Target, TEXT("Police"), LOCTEXT("CuffingTitle", "Police"), LOCTEXT("CuffingBody", "An officer is cuffing you. Stay still or you will be charged with resisting arrest."));
	return EDabdabaArrestBlock::None;
}

void UDabdabaArrestComponent::FinishCuff()
{
	APawn* Target = CuffTarget.Get();
	CuffTarget.Reset();
	UDabdabaArrestComponent* TargetArrest = Get(Target);
	if (!Target || !TargetArrest || TargetArrest->IsCuffed())
	{
		return;
	}
	// A suspect who ran out of reach during the channel resisted; one still within reach is cuffed.
	const float Reach = FDabdabaTuning::Get(this, TEXT("law.cuff_range_cm")) * 1.5f;
	if (!IsWithinReach(GetOwner(), Target, Reach))
	{
		if (UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>())
		{
			Law->ReportCrime(Target, TEXT("resisting_arrest"), Target->GetActorLocation(), GetOwner());
		}
		Tell(LOCTEXT("Resisted", "The suspect pulled away: resisting arrest added to the FIR."));
		return;
	}
	TargetArrest->AuthoritySetCuffed(true, Cast<APawn>(GetOwner()));
	if (UDabdabaActionAnimComponent* Actions = GetOwner()->FindComponentByClass<UDabdabaActionAnimComponent>())
	{
		Actions->PlayFromServer(TEXT("job_police_cuff"));
	}
	Tell(LOCTEXT("Cuffed", "Suspect cuffed. Escort them to the lock-up."));
}

void UDabdabaArrestComponent::AuthoritySetCuffed(bool bInCuffed, APawn* ByOfficer)
{
	bCuffed = bInCuffed;
	bHandsUp = false;
	CuffedByOfficer = ByOfficer;
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr)
	{
		if (bInCuffed)
		{
			Movement->DisableMovement();
		}
		else
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
	}
	if (UDabdabaCombatComponent* Combat = GetOwner()->FindComponentByClass<UDabdabaCombatComponent>())
	{
		Combat->SetRestrained(bInCuffed);
	}
	if (!bInCuffed)
	{
		AuthoritySetEscort(nullptr);
	}
	OnCuffedChanged.Broadcast(bCuffed);
}

void UDabdabaArrestComponent::OnRep_Cuffed()
{
	OnCuffedChanged.Broadcast(bCuffed);
}

void UDabdabaArrestComponent::AuthoritySetEscort(APawn* Officer)
{
	EscortedBy = Officer;
	SetComponentTickEnabled(Officer != nullptr);
}

void UDabdabaArrestComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// Escort: the cuffed suspect walks just in front of the officer. Server moves it; movement replicates.
	if (!GetOwner()->HasAuthority() || !EscortedBy)
	{
		return;
	}
	if (!IsValid(EscortedBy) || !bCuffed)
	{
		AuthoritySetEscort(nullptr);
		return;
	}
	const float Offset = FDabdabaTuning::Get(this, TEXT("law.escort_offset_cm"));
	const FVector Target = EscortedBy->GetActorLocation() + EscortedBy->GetActorForwardVector() * Offset;
	const FVector Smoothed = FMath::VInterpTo(GetOwner()->GetActorLocation(), Target, DeltaTime, 8.f);
	GetOwner()->SetActorLocation(Smoothed, /*bSweep*/ true);
	GetOwner()->SetActorRotation(EscortedBy->GetActorRotation());
}

EDabdabaArrestBlock UDabdabaArrestComponent::AuthorityFrisk(APawn* Target)
{
	if (!IsActingOfficer())
	{
		return EDabdabaArrestBlock::NotPolice;
	}
	if (!IsWithinReach(GetOwner(), Target, FDabdabaTuning::Get(this, TEXT("law.frisk_range_cm"))))
	{
		return EDabdabaArrestBlock::OutOfRange;
	}
	const UDabdabaArrestComponent* TargetArrest = Get(Target);
	const ADabdabaCharacter* TargetCharacter = Cast<ADabdabaCharacter>(Target);
	const bool bCompliant = (TargetArrest && (TargetArrest->IsCuffed() || TargetArrest->IsHandsUp())) || (TargetCharacter && TargetCharacter->IsDowned());
	if (!bCompliant)
	{
		return EDabdabaArrestBlock::NotCompliant;
	}
	UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	bool bFound = false;
	if (UDabdabaCombatComponent* Combat = Target->FindComponentByClass<UDabdabaCombatComponent>())
	{
		TArray<FName> Illegal;
		Combat->FindIllegalWeapons(Illegal);
		if (Illegal.Num() > 0)
		{
			bFound = true;
			Combat->ConfiscateWeapons(Illegal);
			if (Law)
			{
				Law->ReportCrime(Target, TEXT("unlicensed_weapon"), Target->GetActorLocation(), GetOwner());
			}
			Tell(FText::Format(LOCTEXT("FoundWeapons", "Unlicensed weapons found and seized: {0}."), Illegal.Num()));
		}
	}
	if (UDabdabaJobSubsystem* Jobs = GetWorld()->GetSubsystem<UDabdabaJobSubsystem>())
	{
		if (Jobs->HandleCourierSearched(Target, Cast<APawn>(GetOwner())))
		{
			bFound = true;
			Tell(LOCTEXT("FoundPackage", "A street package was found and seized."));
		}
	}
	if (!bFound)
	{
		Tell(LOCTEXT("Clean", "Nothing illegal found."));
	}
	if (UDabdabaActionAnimComponent* Actions = GetOwner()->FindComponentByClass<UDabdabaActionAnimComponent>())
	{
		Actions->PlayFromServer(TEXT("job_police_frisk"));
	}
	return EDabdabaArrestBlock::None;
}

EDabdabaArrestBlock UDabdabaArrestComponent::AuthorityBook(APawn* Target)
{
	if (!IsActingOfficer())
	{
		return EDabdabaArrestBlock::NotPolice;
	}
	const UDabdabaArrestComponent* TargetArrest = Get(Target);
	if (!TargetArrest || !TargetArrest->IsCuffed())
	{
		return EDabdabaArrestBlock::NotCuffed;
	}
	// Generous: the escorted suspect trails a little behind the officer.
	if (!IsWithinReach(GetOwner(), Target, FDabdabaTuning::Get(this, TEXT("law.cuff_range_cm")) * 3.f))
	{
		return EDabdabaArrestBlock::OutOfRange;
	}
	UDabdabaJailSubsystem* Jail = GetWorld()->GetSubsystem<UDabdabaJailSubsystem>();
	if (!Jail || !Jail->IsAtLockup(Target->GetActorLocation()))
	{
		return EDabdabaArrestBlock::NotAtLockup;
	}
	Jail->BookSuspect(Target, Cast<APawn>(GetOwner()));
	return EDabdabaArrestBlock::None;
}

void UDabdabaArrestComponent::AuthoritySetJailRelease(int64 ReleaseUnix)
{
	JailReleaseUnix = ReleaseUnix;
}

// ---------------------------------------------------------------- RPCs

bool UDabdabaArrestComponent::ServerSetHandsUp_Validate(bool) { return true; }
void UDabdabaArrestComponent::ServerSetHandsUp_Implementation(bool bUp)
{
	if (!bCuffed)
	{
		bHandsUp = bUp;
		if (bUp)
		{
			if (UDabdabaCombatComponent* Combat = GetOwner()->FindComponentByClass<UDabdabaCombatComponent>())
			{
				Combat->Holster();
			}
		}
	}
}

bool UDabdabaArrestComponent::ServerCuff_Validate(APawn*) { return true; }
void UDabdabaArrestComponent::ServerCuff_Implementation(APawn* Target)
{
	const EDabdabaArrestBlock Block = AuthorityStartCuff(Target);
	if (Block != EDabdabaArrestBlock::None)
	{
		Tell(BlockText(Block));
	}
}

bool UDabdabaArrestComponent::ServerUncuff_Validate(APawn*) { return true; }
void UDabdabaArrestComponent::ServerUncuff_Implementation(APawn* Target)
{
	UDabdabaArrestComponent* TargetArrest = Get(Target);
	if (IsActingOfficer() && TargetArrest && TargetArrest->IsCuffed() && IsWithinReach(GetOwner(), Target, FDabdabaTuning::Get(this, TEXT("law.cuff_range_cm"))))
	{
		TargetArrest->AuthoritySetCuffed(false, nullptr);
	}
}

bool UDabdabaArrestComponent::ServerToggleEscort_Validate(APawn*) { return true; }
void UDabdabaArrestComponent::ServerToggleEscort_Implementation(APawn* Target)
{
	UDabdabaArrestComponent* TargetArrest = Get(Target);
	if (!IsActingOfficer() || !TargetArrest || !TargetArrest->IsCuffed())
	{
		Tell(BlockText(IsActingOfficer() ? EDabdabaArrestBlock::NotCuffed : EDabdabaArrestBlock::NotPolice));
		return;
	}
	if (TargetArrest->GetEscortedBy() == GetOwner())
	{
		TargetArrest->AuthoritySetEscort(nullptr);
	}
	else if (IsWithinReach(GetOwner(), Target, FDabdabaTuning::Get(this, TEXT("law.cuff_range_cm"))))
	{
		TargetArrest->AuthoritySetEscort(Cast<APawn>(GetOwner()));
	}
}

bool UDabdabaArrestComponent::ServerFrisk_Validate(APawn*) { return true; }
void UDabdabaArrestComponent::ServerFrisk_Implementation(APawn* Target)
{
	const EDabdabaArrestBlock Block = AuthorityFrisk(Target);
	if (Block != EDabdabaArrestBlock::None)
	{
		Tell(BlockText(Block));
	}
}

bool UDabdabaArrestComponent::ServerBook_Validate(APawn*) { return true; }
void UDabdabaArrestComponent::ServerBook_Implementation(APawn* Target)
{
	const EDabdabaArrestBlock Block = AuthorityBook(Target);
	if (Block != EDabdabaArrestBlock::None)
	{
		Tell(BlockText(Block));
	}
}

bool UDabdabaArrestComponent::ServerCollectEvidence_Validate(ADabdabaEvidenceActor*) { return true; }
void UDabdabaArrestComponent::ServerCollectEvidence_Implementation(ADabdabaEvidenceActor* Item)
{
	if (!IsActingOfficer() || !IsValid(Item) || !IsWithinReach(GetOwner(), Item, FDabdabaTuning::Get(this, TEXT("law.frisk_range_cm"))))
	{
		return;
	}
	if (UDabdabaEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UDabdabaEvidenceSubsystem>())
	{
		const bool bMatched = Evidence->CollectEvidenceActor(Cast<APawn>(GetOwner()), Item);
		Tell(bMatched ? LOCTEXT("CasingMatched", "Casing logged and matched to an open case.") : LOCTEXT("CasingLogged", "Casing logged. No open case matches it yet."));
	}
}

bool UDabdabaArrestComponent::ServerDustVehicle_Validate(AActor*) { return true; }
void UDabdabaArrestComponent::ServerDustVehicle_Implementation(AActor* Vehicle)
{
	if (!IsActingOfficer() || !IsValid(Vehicle) || !IsWithinReach(GetOwner(), Vehicle, FDabdabaTuning::Get(this, TEXT("law.frisk_range_cm")) * 2.f))
	{
		return;
	}
	if (UDabdabaEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UDabdabaEvidenceSubsystem>())
	{
		const int32 Matches = Evidence->DustVehicle(Cast<APawn>(GetOwner()), Vehicle);
		Tell(FText::Format(LOCTEXT("Dusted", "Fingerprints matched to {0} open case(s)."), Matches));
	}
}

bool UDabdabaArrestComponent::ServerRequestWarrant_Validate(const FString& CaseId) { return CaseId.Len() < 128; }
void UDabdabaArrestComponent::ServerRequestWarrant_Implementation(const FString& CaseId)
{
	if (!IsActingOfficer())
	{
		Tell(BlockText(EDabdabaArrestBlock::NotPolice));
		return;
	}
	if (UDabdabaEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UDabdabaEvidenceSubsystem>())
	{
		FText Reason;
		Evidence->RequestWarrant(Cast<APawn>(GetOwner()), CaseId, Reason);
		Tell(Reason);
	}
}

bool UDabdabaArrestComponent::ServerRequestCases_Validate() { return true; }
void UDabdabaArrestComponent::ServerRequestCases_Implementation()
{
	if (!IsActingOfficer())
	{
		return;
	}
	if (const UDabdabaEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UDabdabaEvidenceSubsystem>())
	{
		ClientReceiveCases(Evidence->GetCaseSummaries());
	}
}

void UDabdabaArrestComponent::ClientReceiveCases_Implementation(const TArray<FDabdabaCaseSummary>& Cases)
{
	OnCasesReceived.Broadcast(Cases);
}

bool UDabdabaArrestComponent::ServerPayBail_Validate() { return true; }
void UDabdabaArrestComponent::ServerPayBail_Implementation()
{
	if (UDabdabaJailSubsystem* Jail = GetWorld()->GetSubsystem<UDabdabaJailSubsystem>())
	{
		Jail->PayBail(Cast<APawn>(GetOwner()));
	}
}

#undef LOCTEXT_NAMESPACE
