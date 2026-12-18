// Copyright [Working title]. All rights reserved.

#include "Law/BharatEvidenceActor.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/BharatCollision.h"
#include "GameFramework/Pawn.h"
#include "Law/BharatArrestComponent.h"
#include "Law/BharatFactionComponent.h"
#include "Net/UnrealNetwork.h"

ABharatEvidenceActor::ABharatEvidenceActor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetNetCullDistanceSquared(FMath::Square(8000.f)); // small object relevancy (Technical design: 80 m)

	InteractionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractionSphere"));
	InteractionSphere->SetSphereRadius(40.f);
	InteractionSphere->SetCollisionProfileName(BharatCollision::InteractableProfile);
	RootComponent = InteractionSphere;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(InteractionSphere);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ABharatEvidenceActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatEvidenceActor, WeaponRowId);
}

void ABharatEvidenceActor::InitCasing(const FString& InShooterCharacterId, FName InWeaponRowId, int64 InCreatedUnix, float RetentionSeconds)
{
	ShooterCharacterId = InShooterCharacterId;
	WeaponRowId = InWeaponRowId;
	CreatedUnix = InCreatedUnix;
	SetLifeSpan(FMath::Max(1.f, RetentionSeconds));
}

FText ABharatEvidenceActor::GetInteractionLabel(APawn* User) const
{
	return CanInteract(User) ? NSLOCTEXT("BharatEvidence", "Collect", "Collect") : FText::GetEmpty();
}

bool ABharatEvidenceActor::CanInteract(APawn* User) const
{
	const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(User);
	return Faction && Faction->IsPoliceOnDuty();
}

void ABharatEvidenceActor::Interact(APawn* User)
{
	if (UBharatArrestComponent* Arrest = User ? User->FindComponentByClass<UBharatArrestComponent>() : nullptr)
	{
		Arrest->ServerCollectEvidence(this);
	}
}
