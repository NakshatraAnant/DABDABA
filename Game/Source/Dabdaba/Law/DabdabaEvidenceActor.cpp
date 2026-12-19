// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaEvidenceActor.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DabdabaCollision.h"
#include "GameFramework/Pawn.h"
#include "Law/DabdabaArrestComponent.h"
#include "Law/DabdabaFactionComponent.h"
#include "Net/UnrealNetwork.h"

ADabdabaEvidenceActor::ADabdabaEvidenceActor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetNetCullDistanceSquared(FMath::Square(8000.f)); // small object relevancy (Technical design: 80 m)

	InteractionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionSphere"));
	InteractionSphere->SetSphereRadius(40.f);
	InteractionSphere->SetCollisionProfileName(DabdabaCollision::InteractableProfile);
	RootComponent = InteractionSphere;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(InteractionSphere);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ADabdabaEvidenceActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADabdabaEvidenceActor, WeaponRowId);
}

void ADabdabaEvidenceActor::InitCasing(const FString& InShooterCharacterId, FName InWeaponRowId, int64 InCreatedUnix, float RetentionSeconds)
{
	ShooterCharacterId = InShooterCharacterId;
	WeaponRowId = InWeaponRowId;
	CreatedUnix = InCreatedUnix;
	SetLifeSpan(FMath::Max(1.f, RetentionSeconds));
}

FText ADabdabaEvidenceActor::GetInteractionLabel(APawn* User) const
{
	return CanInteract(User) ? NSLOCTEXT("DabdabaEvidence", "Collect", "Collect") : FText::GetEmpty();
}

bool ADabdabaEvidenceActor::CanInteract(APawn* User) const
{
	const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(User);
	return Faction && Faction->IsPoliceOnDuty();
}

void ADabdabaEvidenceActor::Interact(APawn* User)
{
	if (UDabdabaArrestComponent* Arrest = User ? User->FindComponentByClass<UDabdabaArrestComponent>() : nullptr)
	{
		Arrest->ServerCollectEvidence(this);
	}
}
