// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaWantedComponent.h"

#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaComponentInjection.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Law/DabdabaEvidenceSubsystem.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Net/UnrealNetwork.h"

DABDABA_INJECT_COMPONENT(ADabdabaCharacter, UDabdabaWantedComponent, EDabdabaInjectWhere::Server);

namespace
{
	/** Visibility is checked twice a second: traces for every wanted player every frame would cost too much CPU. */
	constexpr float VisibilityIntervalS = 0.5f;
}

UDabdabaWantedComponent::UDabdabaWantedComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	SetIsReplicatedByDefault(true);
}

UDabdabaWantedComponent* UDabdabaWantedComponent::Get(const AActor* Actor)
{
	return Actor ? Actor->FindComponentByClass<UDabdabaWantedComponent>() : nullptr;
}

void UDabdabaWantedComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Everyone sees the level (police need it, and the wanted marker is public); progress is the owner's HUD only.
	DOREPLIFETIME(UDabdabaWantedComponent, FirLevel);
	DOREPLIFETIME_CONDITION(UDabdabaWantedComponent, bPoliceNearby, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDabdabaWantedComponent, ClearProgress, COND_OwnerOnly);
}

void UDabdabaWantedComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickEnabled(GetOwner() && GetOwner()->HasAuthority());
}

double UDabdabaWantedComponent::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

int32 UDabdabaWantedComponent::ApplyCrime(FName CrimeId, int32 CrimeLevel)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return FirLevel;
	}
	const dabdaba::rules::FEscalationRules Escalation = DabdabaLaw::BuildEscalation(this);
	const int32 MaxLevel = FDabdabaTuning::MaxFirLevel(this);
	const int32 NewLevel = dabdaba::rules::ApplyCrime(State, CrimeLevel, static_cast<double>(DabdabaGameplay::NowUnix(this)), MaxLevel, Escalation);
	ActiveCharges.Add(CrimeId);
	LastAggressionTime = Now();
	SetLevel(NewLevel);
	return NewLevel;
}

void UDabdabaWantedComponent::ClearWanted()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	dabdaba::rules::ResetWanted(State);
	ActiveCharges.Reset();
	ClearProgress = 0.f;
	SetLevel(0);
}

void UDabdabaWantedComponent::DebugSetLevel(int32 Level)
{
	State.Level = FMath::Clamp(Level, 0, FDabdabaTuning::MaxFirLevel(this));
	State.SecondsOutOfSight = 0.0;
	if (State.Level == 0)
	{
		ActiveCharges.Reset();
	}
	SetLevel(State.Level);
}

void UDabdabaWantedComponent::SetLevel(int32 NewLevel)
{
	const int32 OldLevel = FirLevel;
	FirLevel = NewLevel;
	if (OldLevel == NewLevel)
	{
		return;
	}
	OnFirLevelChanged.Broadcast(NewLevel, OldLevel);
	if (UDabdabaLawSubsystem* Law = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaLawSubsystem>() : nullptr)
	{
		Law->NotifyFirLevelChanged(Cast<APawn>(GetOwner()), NewLevel, OldLevel);
	}
}

void UDabdabaWantedComponent::OnRep_FirLevel(int32 OldLevel)
{
	OnFirLevelChanged.Broadcast(FirLevel, OldLevel);
}

void UDabdabaWantedComponent::NoteAggression(AActor* Victim)
{
	LastAggressionTime = Now();
	if (UDabdabaWantedComponent* VictimWanted = Get(Victim))
	{
		VictimWanted->NoteAttackedBy(GetOwner());
	}
}

void UDabdabaWantedComponent::NoteAttackedBy(AActor* Attacker)
{
	if (Attacker)
	{
		RecentAttackers.Add(Attacker, Now());
	}
}

void UDabdabaWantedComponent::NoteInteraction(AActor* Other)
{
	if (Other && Other != GetOwner())
	{
		RecentInteractions.Add(Other, Now());
		if (UDabdabaWantedComponent* OtherWanted = Get(Other))
		{
			OtherWanted->RecentInteractions.Add(GetOwner(), Now());
		}
	}
}

bool UDabdabaWantedComponent::WasAttackedBy(const AActor* Attacker, float WindowSeconds) const
{
	const double* When = RecentAttackers.Find(TWeakObjectPtr<AActor>(const_cast<AActor*>(Attacker)));
	return When && Now() - *When <= WindowSeconds;
}

bool UDabdabaWantedComponent::HadInteractionWith(const AActor* Other, float WindowSeconds) const
{
	const double* When = RecentInteractions.Find(TWeakObjectPtr<AActor>(const_cast<AActor*>(Other)));
	return When && Now() - *When <= WindowSeconds;
}

bool UDabdabaWantedComponent::HasEngaged(float WindowSeconds) const
{
	return FirLevel > 0 || Now() - LastAggressionTime <= WindowSeconds;
}

bool UDabdabaWantedComponent::IsSeenByAny(const UWorld* World, const FVector& TargetEyes, const AActor* Target, const TArray<APawn*>& Police, float SightCm)
{
	for (const APawn* Officer : Police)
	{
		if (!Officer || Officer == Target)
		{
			continue;
		}
		const FVector OfficerEyes = DabdabaGameplay::EyeLocation(Officer);
		if (FVector::DistSquared(OfficerEyes, TargetEyes) > FMath::Square(SightCm))
		{
			continue;
		}
		if (DabdabaGameplay::HasLineOfSight(World, OfficerEyes, TargetEyes, Officer, Target))
		{
			return true;
		}
	}
	return false;
}

void UDabdabaWantedComponent::UpdateVisibility(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	const UDabdabaLawSubsystem* Law = World ? World->GetSubsystem<UDabdabaLawSubsystem>() : nullptr;
	if (!Law || !Owner)
	{
		return;
	}
	const FVector Eyes = DabdabaGameplay::EyeLocation(Owner);
	const float SightCm = FDabdabaTuning::Get(this, TEXT("law.police_sight_m")) * 100.f;
	const bool bByPolice = IsSeenByAny(World, Eyes, Owner, Law->GetAllPolicePawns(), SightCm);
	const UDabdabaEvidenceSubsystem* Evidence = World->GetSubsystem<UDabdabaEvidenceSubsystem>();
	const bool bByCamera = Evidence && Evidence->IsSeenByAnyCamera(Eyes, Owner);
	bPoliceNearby = bByPolice;

	const dabdaba::rules::FFirLevelTable Table = DabdabaLaw::BuildFirTable(this);
	if (dabdaba::rules::TickWantedClearing(State, DeltaSeconds, bByPolice || bByCamera, Table))
	{
		ActiveCharges.Reset();
		DabdabaGameplay::Notify(Owner, TEXT("Police"), NSLOCTEXT("DabdabaLaw", "ClearedTitle", "Heat is off"),
			NSLOCTEXT("DabdabaLaw", "ClearedBody", "The police have lost your trail. Evidence can still lead to a warrant."));
	}
	ClearProgress = static_cast<float>(dabdaba::rules::ClearingProgress(State, Table));
	SetLevel(State.Level);
}

void UDabdabaWantedComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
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
	const double Cutoff = Now() - FDabdabaTuning::Get(this, TEXT("law.rp_context_window_s")) * 2.0;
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

bool UDabdabaWantedComponent::ServerReportWitnessedCrime_Validate(APawn* Suspect)
{
	return true;
}

void UDabdabaWantedComponent::ServerReportWitnessedCrime_Implementation(APawn* Suspect)
{
	APawn* Reporter = Cast<APawn>(GetOwner());
	if (!Reporter || !IsValid(Suspect) || Suspect == Reporter)
	{
		return;
	}
	if (UDabdabaEvidenceSubsystem* Evidence = GetWorld()->GetSubsystem<UDabdabaEvidenceSubsystem>())
	{
		const bool bAccepted = Evidence->AddPlayerReport(Reporter, Suspect);
		DabdabaGameplay::Notify(Reporter, TEXT("Police"), NSLOCTEXT("DabdabaLaw", "ReportTitle", "Report"),
			bAccepted ? NSLOCTEXT("DabdabaLaw", "ReportAccepted", "Thank you. Your statement is on file.")
			          : NSLOCTEXT("DabdabaLaw", "ReportRejected", "The police have no open case you could have witnessed."));
	}
}
