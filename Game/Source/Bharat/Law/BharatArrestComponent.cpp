// Copyright [Working title]. All rights reserved.

#include "Law/BharatArrestComponent.h"

#include "Character/BharatCharacter.h"
#include "Combat/BharatCombatComponent.h"
#include "Core/BharatComponentInjection.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Law/BharatEvidenceActor.h"
#include "Law/BharatEvidenceSubsystem.h"
#include "Law/BharatFactionComponent.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatJailSubsystem.h"
#include "Law/BharatLawSubsystem.h"
#include "Law/BharatWantedComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "BharatArrest"

BHARAT_INJECT_COMPONENT(ABharatCharacter, UBharatArrestComponent, EBharatInjectWhere::Server);

UBharatArrestComponent::UBharatArrestComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

UBharatArrestComponent* UBharatArrestComponent::Get(const AActor* Actor)
{
	return Actor ? Actor->FindComponentByClass<UBharatArrestComponent>() : nullptr;
}

void UBharatArrestComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBharatArrestComponent, bCuffed);
	DOREPLIFETIME(UBharatArrestComponent, bHandsUp);
	DOREPLIFETIME(UBharatArrestComponent, EscortedBy);
	DOREPLIFETIME_CONDITION(UBharatArrestComponent, JailReleaseUnix, COND_OwnerOnly);
}

void UBharatArrestComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CuffTimer);
	}
	Super::EndPlay(EndPlayReason);
}

bool UBharatArrestComponent::IsWithinReach(const AActor* A, const AActor* B, float RangeCm)
{
	return A && B && FVector::DistSquared(A->GetActorLocation(), B->GetActorLocation()) <= FMath::Square(RangeCm);
}

bool UBharatArrestComponent::IsActingOfficer() const
{
	if (bNpcPolice)
	{
		return true;
	}
	const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(GetOwner());
	return Faction && Faction->IsPoliceOnDuty();
}

EBharatArrestBlock UBharatArrestComponent::CanArrest(const APawn* Target) const
{
	if (!IsActingOfficer())
	{
		return EBharatArrestBlock::NotPolice;
	}
	if (!IsValid(Target) || Target == GetOwner())
	{
		return EBharatArrestBlock::NoTarget;
	}
	if (bCuffed)
	{
		return EBharatArrestBlock::Busy;
	}
	if (!IsWithinReach(GetOwner(), Target, FBharatTuning::Get(this, TEXT("law.cuff_range_cm"))))
	{
		return EBharatArrestBlock::OutOfRange;
	}
	const UBharatWantedComponent* Wanted = UBharatWantedComponent::Get(Target);
	const UBharatEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UBharatEvidenceSubsystem>();
	FBharatWarrant Warrant;
	const bool bHasWarrant = Evidence && Evidence->FindWarrant(BharatGameplay::GetCharacterId(Target), Warrant);
	if ((!Wanted || Wanted->GetFirLevel() <= 0) && !bHasWarrant)
	{
		return EBharatArrestBlock::NotWanted;
	}
	return EBharatArrestBlock::None;
}

FText UBharatArrestComponent::BlockText(EBharatArrestBlock Block)
{
	switch (Block)
	{
	case EBharatArrestBlock::NotPolice: return LOCTEXT("NotPolice", "Only on-duty police can do that.");
	case EBharatArrestBlock::NoTarget: return LOCTEXT("NoTarget", "Nobody to arrest.");
	case EBharatArrestBlock::OutOfRange: return LOCTEXT("OutOfRange", "Get closer.");
	case EBharatArrestBlock::NotWanted: return LOCTEXT("NotWanted", "No FIR and no warrant: you cannot arrest them.");
	case EBharatArrestBlock::AlreadyCuffed: return LOCTEXT("AlreadyCuffed", "Already in cuffs.");
	case EBharatArrestBlock::NotCuffed: return LOCTEXT("NotCuffed", "Cuff them first.");
	case EBharatArrestBlock::NotAtLockup: return LOCTEXT("NotAtLockup", "Bring them to the lock-up to book them.");
	case EBharatArrestBlock::Busy: return LOCTEXT("Busy", "You cannot do that now.");
	case EBharatArrestBlock::NotCompliant: return LOCTEXT("NotCompliant", "They must have their hands up, be cuffed or be down.");
	default: return FText::GetEmpty();
	}
}

void UBharatArrestComponent::Tell(const FText& Message) const
{
	BharatGameplay::Notify(GetOwner(), TEXT("Police"), LOCTEXT("ArrestTitle", "Arrest"), Message);
}

EBharatArrestBlock UBharatArrestComponent::AuthorityStartCuff(APawn* Target)
{
	EBharatArrestBlock Block = CanArrest(Target);
	UBharatArrestComponent* TargetArrest = Get(Target);
	if (Block == EBharatArrestBlock::None && (!TargetArrest || TargetArrest->IsCuffed()))
	{
		Block = TargetArrest ? EBharatArrestBlock::AlreadyCuffed : EBharatArrestBlock::NoTarget;
	}
	if (Block == EBharatArrestBlock::None && GetWorld()->GetTimerManager().IsTimerActive(CuffTimer))
	{
		Block = EBharatArrestBlock::Busy;
	}
	if (Block != EBharatArrestBlock::None)
	{
		return Block;
	}
	CuffTarget = Target;
	GetWorld()->GetTimerManager().SetTimer(CuffTimer, FTimerDelegate::CreateUObject(this, &UBharatArrestComponent::FinishCuff), FBharatTuning::Get(this, TEXT("law.cuff_seconds")), false);
	BharatGameplay::Notify(Target, TEXT("Police"), LOCTEXT("CuffingTitle", "Police"), LOCTEXT("CuffingBody", "An officer is cuffing you. Stay still or you will be charged with resisting arrest."));
	return EBharatArrestBlock::None;
}

void UBharatArrestComponent::FinishCuff()
{
	APawn* Target = CuffTarget.Get();
	CuffTarget.Reset();
	UBharatArrestComponent* TargetArrest = Get(Target);
	if (!Target || !TargetArrest || TargetArrest->IsCuffed())
	{
		return;
	}
	// A suspect who ran out of reach during the channel resisted; one still within reach is cuffed.
	const float Reach = FBharatTuning::Get(this, TEXT("law.cuff_range_cm")) * 1.5f;
	if (!IsWithinReach(GetOwner(), Target, Reach))
	{
		if (UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>())
		{
			Law->ReportCrime(Target, TEXT("resisting_arrest"), Target->GetActorLocation(), GetOwner());
		}
		Tell(LOCTEXT("Resisted", "The suspect pulled away: resisting arrest added to the FIR."));
		return;
	}
	TargetArrest->AuthoritySetCuffed(true, Cast<APawn>(GetOwner()));
	Tell(LOCTEXT("Cuffed", "Suspect cuffed. Escort them to the lock-up."));
}

void UBharatArrestComponent::AuthoritySetCuffed(bool bInCuffed, APawn* ByOfficer)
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
	if (UBharatCombatComponent* Combat = GetOwner()->FindComponentByClass<UBharatCombatComponent>())
	{
		Combat->SetRestrained(bInCuffed);
	}
	if (!bInCuffed)
	{
		AuthoritySetEscort(nullptr);
	}
	OnCuffedChanged.Broadcast(bCuffed);
}

void UBharatArrestComponent::OnRep_Cuffed()
{
	OnCuffedChanged.Broadcast(bCuffed);
}

void UBharatArrestComponent::AuthoritySetEscort(APawn* Officer)
{
	EscortedBy = Officer;
	SetComponentTickEnabled(Officer != nullptr);
}

void UBharatArrestComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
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
	const float Offset = FBharatTuning::Get(this, TEXT("law.escort_offset_cm"));
	const FVector Target = EscortedBy->GetActorLocation() + EscortedBy->GetActorForwardVector() * Offset;
	const FVector Smoothed = FMath::VInterpTo(GetOwner()->GetActorLocation(), Target, DeltaTime, 8.f);
	GetOwner()->SetActorLocation(Smoothed, /*bSweep*/ true);
	GetOwner()->SetActorRotation(EscortedBy->GetActorRotation());
}

EBharatArrestBlock UBharatArrestComponent::AuthorityFrisk(APawn* Target)
{
	if (!IsActingOfficer())
	{
		return EBharatArrestBlock::NotPolice;
	}
	if (!IsWithinReach(GetOwner(), Target, FBharatTuning::Get(this, TEXT("law.frisk_range_cm"))))
	{
		return EBharatArrestBlock::OutOfRange;
	}
	const UBharatArrestComponent* TargetArrest = Get(Target);
	const ABharatCharacter* TargetCharacter = Cast<ABharatCharacter>(Target);
	const bool bCompliant = (TargetArrest && (TargetArrest->IsCuffed() || TargetArrest->IsHandsUp())) || (TargetCharacter && TargetCharacter->IsDowned());
	if (!bCompliant)
	{
		return EBharatArrestBlock::NotCompliant;
	}
	UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	bool bFound = false;
	if (UBharatCombatComponent* Combat = Target->FindComponentByClass<UBharatCombatComponent>())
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
	if (UBharatJobSubsystem* Jobs = GetWorld()->GetSubsystem<UBharatJobSubsystem>())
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
	return EBharatArrestBlock::None;
}

EBharatArrestBlock UBharatArrestComponent::AuthorityBook(APawn* Target)
{
	if (!IsActingOfficer())
	{
		return EBharatArrestBlock::NotPolice;
	}
	const UBharatArrestComponent* TargetArrest = Get(Target);
	if (!TargetArrest || !TargetArrest->IsCuffed())
	{
		return EBharatArrestBlock::NotCuffed;
	}
	// Generous: the escorted suspect trails a little behind the officer.
	if (!IsWithinReach(GetOwner(), Target, FBharatTuning::Get(this, TEXT("law.cuff_range_cm")) * 3.f))
	{
		return EBharatArrestBlock::OutOfRange;
	}
	UBharatJailSubsystem* Jail = GetWorld()->GetSubsystem<UBharatJailSubsystem>();
	if (!Jail || !Jail->IsAtLockup(Target->GetActorLocation()))
	{
		return EBharatArrestBlock::NotAtLockup;
	}
	Jail->BookSuspect(Target, Cast<APawn>(GetOwner()));
	return EBharatArrestBlock::None;
}

void UBharatArrestComponent::AuthoritySetJailRelease(int64 ReleaseUnix)
{
	JailReleaseUnix = ReleaseUnix;
}

// ---------------------------------------------------------------- RPCs

bool UBharatArrestComponent::ServerSetHandsUp_Validate(bool) { return true; }
void UBharatArrestComponent::ServerSetHandsUp_Implementation(bool bUp)
{
	if (!bCuffed)
	{
		bHandsUp = bUp;
		if (bUp)
		{
			if (UBharatCombatComponent* Combat = GetOwner()->FindComponentByClass<UBharatCombatComponent>())
			{
				Combat->Holster();
			}
		}
	}
}

bool UBharatArrestComponent::ServerCuff_Validate(APawn*) { return true; }
void UBharatArrestComponent::ServerCuff_Implementation(APawn* Target)
{
	const EBharatArrestBlock Block = AuthorityStartCuff(Target);
	if (Block != EBharatArrestBlock::None)
	{
		Tell(BlockText(Block));
	}
}

bool UBharatArrestComponent::ServerUncuff_Validate(APawn*) { return true; }
void UBharatArrestComponent::ServerUncuff_Implementation(APawn* Target)
{
	UBharatArrestComponent* TargetArrest = Get(Target);
	if (IsActingOfficer() && TargetArrest && TargetArrest->IsCuffed() && IsWithinReach(GetOwner(), Target, FBharatTuning::Get(this, TEXT("law.cuff_range_cm"))))
	{
		TargetArrest->AuthoritySetCuffed(false, nullptr);
	}
}

bool UBharatArrestComponent::ServerToggleEscort_Validate(APawn*) { return true; }
void UBharatArrestComponent::ServerToggleEscort_Implementation(APawn* Target)
{
	UBharatArrestComponent* TargetArrest = Get(Target);
	if (!IsActingOfficer() || !TargetArrest || !TargetArrest->IsCuffed())
	{
		Tell(BlockText(IsActingOfficer() ? EBharatArrestBlock::NotCuffed : EBharatArrestBlock::NotPolice));
		return;
	}
	if (TargetArrest->GetEscortedBy() == GetOwner())
	{
		TargetArrest->AuthoritySetEscort(nullptr);
	}
	else if (IsWithinReach(GetOwner(), Target, FBharatTuning::Get(this, TEXT("law.cuff_range_cm"))))
	{
		TargetArrest->AuthoritySetEscort(Cast<APawn>(GetOwner()));
	}
}

bool UBharatArrestComponent::ServerFrisk_Validate(APawn*) { return true; }
void UBharatArrestComponent::ServerFrisk_Implementation(APawn* Target)
{
	const EBharatArrestBlock Block = AuthorityFrisk(Target);
	if (Block != EBharatArrestBlock::None)
	{
		Tell(BlockText(Block));
	}
}

bool UBharatArrestComponent::ServerBook_Validate(APawn*) { return true; }
void UBharatArrestComponent::ServerBook_Implementation(APawn* Target)
{
	const EBharatArrestBlock Block = AuthorityBook(Target);
	if (Block != EBharatArrestBlock::None)
	{
		Tell(BlockText(Block));
	}
}

bool UBharatArrestComponent::ServerCollectEvidence_Validate(ABharatEvidenceActor*) { return true; }
void UBharatArrestComponent::ServerCollectEvidence_Implementation(ABharatEvidenceActor* Item)
{
	if (!IsActingOfficer() || !IsValid(Item) || !IsWithinReach(GetOwner(), Item, FBharatTuning::Get(this, TEXT("law.frisk_range_cm"))))
	{
		return;
	}
	if (UBharatEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UBharatEvidenceSubsystem>())
	{
		const bool bMatched = Evidence->CollectEvidenceActor(Cast<APawn>(GetOwner()), Item);
		Tell(bMatched ? LOCTEXT("CasingMatched", "Casing logged and matched to an open case.") : LOCTEXT("CasingLogged", "Casing logged. No open case matches it yet."));
	}
}

bool UBharatArrestComponent::ServerDustVehicle_Validate(AActor*) { return true; }
void UBharatArrestComponent::ServerDustVehicle_Implementation(AActor* Vehicle)
{
	if (!IsActingOfficer() || !IsValid(Vehicle) || !IsWithinReach(GetOwner(), Vehicle, FBharatTuning::Get(this, TEXT("law.frisk_range_cm")) * 2.f))
	{
		return;
	}
	if (UBharatEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UBharatEvidenceSubsystem>())
	{
		const int32 Matches = Evidence->DustVehicle(Cast<APawn>(GetOwner()), Vehicle);
		Tell(FText::Format(LOCTEXT("Dusted", "Fingerprints matched to {0} open case(s)."), Matches));
	}
}

bool UBharatArrestComponent::ServerRequestWarrant_Validate(const FString& CaseId) { return CaseId.Len() < 128; }
void UBharatArrestComponent::ServerRequestWarrant_Implementation(const FString& CaseId)
{
	if (!IsActingOfficer())
	{
		Tell(BlockText(EBharatArrestBlock::NotPolice));
		return;
	}
	if (UBharatEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UBharatEvidenceSubsystem>())
	{
		FText Reason;
		Evidence->RequestWarrant(Cast<APawn>(GetOwner()), CaseId, Reason);
		Tell(Reason);
	}
}

bool UBharatArrestComponent::ServerRequestCases_Validate() { return true; }
void UBharatArrestComponent::ServerRequestCases_Implementation()
{
	if (!IsActingOfficer())
	{
		return;
	}
	if (const UBharatEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UBharatEvidenceSubsystem>())
	{
		ClientReceiveCases(Evidence->GetCaseSummaries());
	}
}

void UBharatArrestComponent::ClientReceiveCases_Implementation(const TArray<FBharatCaseSummary>& Cases)
{
	OnCasesReceived.Broadcast(Cases);
}

bool UBharatArrestComponent::ServerPayBail_Validate() { return true; }
void UBharatArrestComponent::ServerPayBail_Implementation()
{
	if (UBharatJailSubsystem* Jail = GetWorld()->GetSubsystem<UBharatJailSubsystem>())
	{
		Jail->PayBail(Cast<APawn>(GetOwner()));
	}
}

#undef LOCTEXT_NAMESPACE
