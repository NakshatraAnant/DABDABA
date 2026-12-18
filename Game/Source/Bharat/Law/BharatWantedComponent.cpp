// Copyright [Working title]. All rights reserved.

#include "Law/BharatWantedComponent.h"

#include "Character/BharatCharacter.h"
#include "Core/BharatComponentInjection.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Law/BharatEvidenceSubsystem.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatLawSubsystem.h"
#include "Net/UnrealNetwork.h"

BHARAT_INJECT_COMPONENT(ABharatCharacter, UBharatWantedComponent, EBharatInjectWhere::Server);

namespace
{
	/** Visibility is checked twice a second: traces for every wanted player every frame would cost too much CPU. */
	constexpr float VisibilityIntervalS = 0.5f;
}

UBharatWantedComponent::UBharatWantedComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(true);
}

UBharatWantedComponent* UBharatWantedComponent::Get(const AActor* Actor)
{
	return Actor ? Actor->FindComponentByClass<UBharatWantedComponent>() : nullptr;
}

void UBharatWantedComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Everyone sees the level (police need it, and the wanted marker is public); progress is the owner's HUD only.
	DOREPLIFETIME(UBharatWantedComponent, FirLevel);
	DOREPLIFETIME_CONDITION(UBharatWantedComponent, bPoliceNearby, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBharatWantedComponent, ClearProgress, COND_OwnerOnly);
}

void UBharatWantedComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickEnabled(GetOwner() && GetOwner()->HasAuthority());
}

double UBharatWantedComponent::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

int32 UBharatWantedComponent::ApplyCrime(FName CrimeId, int32 CrimeLevel)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return FirLevel;
	}
	const bharat::rules::FEscalationRules Escalation = BharatLaw::BuildEscalation(this);
	const int32 MaxLevel = FBharatTuning::MaxFirLevel(this);
	const int32 NewLevel = bharat::rules::ApplyCrime(State, CrimeLevel, static_cast<double>(BharatGameplay::NowUnix(this)), MaxLevel, Escalation);
	ActiveCharges.Add(CrimeId);
	LastAggressionTime = Now();
	SetLevel(NewLevel);
	return NewLevel;
}

void UBharatWantedComponent::ClearWanted()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	bharat::rules::ResetWanted(State);
	ActiveCharges.Reset();
	ClearProgress = 0.f;
	SetLevel(0);
}

void UBharatWantedComponent::DebugSetLevel(int32 Level)
{
	State.Level = FMath::Clamp(Level, 0, FBharatTuning::MaxFirLevel(this));
	State.SecondsOutOfSight = 0.0;
	if (State.Level == 0)
	{
		ActiveCharges.Reset();
	}
	SetLevel(State.Level);
}

void UBharatWantedComponent::SetLevel(int32 NewLevel)
{
	const int32 OldLevel = FirLevel;
	FirLevel = NewLevel;
	if (OldLevel == NewLevel)
	{
		return;
	}
	OnFirLevelChanged.Broadcast(NewLevel, OldLevel);
	if (UBharatLawSubsystem* Law = GetWorld() ? GetWorld()->GetSubsystem<UBharatLawSubsystem>() : nullptr)
	{
		Law->NotifyFirLevelChanged(Cast<APawn>(GetOwner()), NewLevel, OldLevel);
	}
}

void UBharatWantedComponent::OnRep_FirLevel(int32 OldLevel)
{
	OnFirLevelChanged.Broadcast(FirLevel, OldLevel);
}

void UBharatWantedComponent::NoteAggression(AActor* Victim)
{
	LastAggressionTime = Now();
	if (UBharatWantedComponent* VictimWanted = Get(Victim))
	{
		VictimWanted->NoteAttackedBy(GetOwner());
	}
}

void UBharatWantedComponent::NoteAttackedBy(AActor* Attacker)
{
	if (Attacker)
	{
		RecentAttackers.Add(Attacker, Now());
	}
}

void UBharatWantedComponent::NoteInteraction(AActor* Other)
{
	if (Other && Other != GetOwner())
	{
		RecentInteractions.Add(Other, Now());
		if (UBharatWantedComponent* OtherWanted = Get(Other))
		{
			OtherWanted->RecentInteractions.Add(GetOwner(), Now());
		}
	}
}

bool UBharatWantedComponent::WasAttackedBy(const AActor* Attacker, float WindowSeconds) const
{
	const double* When = RecentAttackers.Find(TWeakObjectPtr<AActor>(const_cast<AActor*>(Attacker)));
	return When && Now() - *When <= WindowSeconds;
}

bool UBharatWantedComponent::HadInteractionWith(const AActor* Other, float WindowSeconds) const
{
	const double* When = RecentInteractions.Find(TWeakObjectPtr<AActor>(const_cast<AActor*>(Other)));
	return When && Now() - *When <= WindowSeconds;
}

bool UBharatWantedComponent::HasEngaged(float WindowSeconds) const
{
	return FirLevel > 0 || Now() - LastAggressionTime <= WindowSeconds;
}

bool UBharatWantedComponent::IsSeenByAny(const UWorld* World, const FVector& TargetEyes, const AActor* Target, const TArray<APawn*>& Police, float SightCm)
{
	for (const APawn* Officer : Police)
	{
		if (!Officer || Officer == Target)
		{
			continue;
		}
		const FVector OfficerEyes = BharatGameplay::EyeLocation(Officer);
		if (FVector::DistSquared(OfficerEyes, TargetEyes) > FMath::Square(SightCm))
		{
			continue;
		}
		if (BharatGameplay::HasLineOfSight(World, OfficerEyes, TargetEyes, Officer, Target))
		{
			return true;
		}
	}
	return false;
}

void UBharatWantedComponent::UpdateVisibility(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	const UBharatLawSubsystem* Law = World ? World->GetSubsystem<UBharatLawSubsystem>() : nullptr;
	if (!Law || !Owner)
	{
		return;
	}
	const FVector Eyes = BharatGameplay::EyeLocation(Owner);
	const float SightCm = FBharatTuning::Get(this, TEXT("law.police_sight_m")) * 100.f;
	const bool bByPolice = IsSeenByAny(World, Eyes, Owner, Law->GetAllPolicePawns(), SightCm);
	const UBharatEvidenceSubsystem* Evidence = World->GetSubsystem<UBharatEvidenceSubsystem>();
	const bool bByCamera = Evidence && Evidence->IsSeenByAnyCamera(Eyes, Owner);
	bPoliceNearby = bByPolice;

	const bharat::rules::FFirLevelTable Table = BharatLaw::BuildFirTable(this);
	if (bharat::rules::TickWantedClearing(State, DeltaSeconds, bByPolice || bByCamera, Table))
	{
		ActiveCharges.Reset();
		BharatGameplay::Notify(Owner, TEXT("Police"), NSLOCTEXT("BharatLaw", "ClearedTitle", "Heat is off"),
			NSLOCTEXT("BharatLaw", "ClearedBody", "The police have lost your trail. Evidence can still lead to a warrant."));
	}
	ClearProgress = static_cast<float>(bharat::rules::ClearingProgress(State, Table));
	SetLevel(State.Level);
}

void UBharatWantedComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	VisibilityAccumulator += DeltaTime;
	if (VisibilityAccumulator < VisibilityIntervalS)
	{
		return;
	}
	const float Step = VisibilityAccumulator;
	VisibilityAccumulator = 0.f;
	if (FirLevel > 0)
	{
		UpdateVisibility(Step);
	}
	else if (bPoliceNearby)
	{
		bPoliceNearby = false;
	}
	// Forget old attacks and conversations so the maps stay small on a full server.
	const double Cutoff = Now() - FBharatTuning::Get(this, TEXT("law.rp_context_window_s")) * 2.0;
	for (auto It = RecentAttackers.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || It.Value() < Cutoff)
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = RecentInteractions.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || It.Value() < Cutoff)
		{
			It.RemoveCurrent();
		}
	}
}

bool UBharatWantedComponent::ServerReportWitnessedCrime_Validate(APawn* Suspect)
{
	return true;
}

void UBharatWantedComponent::ServerReportWitnessedCrime_Implementation(APawn* Suspect)
{
	APawn* Reporter = Cast<APawn>(GetOwner());
	if (!Reporter || !IsValid(Suspect) || Suspect == Reporter)
	{
		return;
	}
	if (UBharatEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UBharatEvidenceSubsystem>())
	{
		const bool bAccepted = Evidence->AddPlayerReport(Reporter, Suspect);
		BharatGameplay::Notify(Reporter, TEXT("Police"), NSLOCTEXT("BharatLaw", "ReportTitle", "Report"),
			bAccepted ? NSLOCTEXT("BharatLaw", "ReportAccepted", "Thank you. Your statement is on file.")
			          : NSLOCTEXT("BharatLaw", "ReportRejected", "The police have no open case you could have witnessed."));
	}
}
