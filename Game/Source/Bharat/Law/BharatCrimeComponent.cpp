// Copyright [Working title]. All rights reserved.

#include "Law/BharatCrimeComponent.h"

#include "Character/BharatCharacter.h"
#include "Core/BharatComponentInjection.h"
#include "Economy/BharatShopActor.h"
#include "Engine/World.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatHeistSubsystem.h"
#include "Net/UnrealNetwork.h"

BHARAT_INJECT_COMPONENT(ABharatCharacter, UBharatCrimeComponent, EBharatInjectWhere::Server);

UBharatCrimeComponent::UBharatCrimeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

UBharatCrimeComponent* UBharatCrimeComponent::Get(const AActor* Character)
{
	return Character ? Character->FindComponentByClass<UBharatCrimeComponent>() : nullptr;
}

void UBharatCrimeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UBharatCrimeComponent, HeistView, COND_OwnerOnly);
}

void UBharatCrimeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const UWorld* World = GetWorld();
	const bool bServer = World && GetOwner() && GetOwner()->HasAuthority();
	if (UBharatHeistSubsystem* Heists = bServer ? World->GetSubsystem<UBharatHeistSubsystem>() : nullptr)
	{
		Heists->RemoveMember(Cast<ABharatCharacter>(GetOwner()));
	}
	Super::EndPlay(EndPlayReason);
}

void UBharatCrimeComponent::SetHeistView(const FBharatHeistView& View)
{
	HeistView = View;
	OnHeistViewChanged.Broadcast(HeistView);
}

void UBharatCrimeComponent::OnRep_HeistView()
{
	OnHeistViewChanged.Broadcast(HeistView);
}

void UBharatCrimeComponent::ClientHeistInvite_Implementation(const FText& LeaderName, FName HeistId)
{
	OnHeistInvite.Broadcast(LeaderName, HeistId);
}

// Every argument is an object reference, a name or a flag, so there is no malformed value to kick for; the subsystems
// check the meaning of each one.
bool UBharatCrimeComponent::ServerRobShop_Validate(ABharatShopActor*) { return true; }
void UBharatCrimeComponent::ServerRobShop_Implementation(ABharatShopActor* Shop)
{
	if (IsValid(Shop))
	{
		FText Reason;
		Shop->TryStartRobbery(Cast<APawn>(GetOwner()), Reason);
		BharatGameplay::Notify(GetOwner(), TEXT("Messages"), NSLOCTEXT("BharatShop", "RobberyTitle", "Robbery"), Reason);
	}
}

bool UBharatCrimeComponent::ServerPlanHeist_Validate(FName) { return true; }
void UBharatCrimeComponent::ServerPlanHeist_Implementation(FName HeistId)
{
	if (UBharatHeistSubsystem* Heists = GetWorld()->GetSubsystem<UBharatHeistSubsystem>())
	{
		Heists->PlanHeist(Cast<ABharatCharacter>(GetOwner()), HeistId);
	}
}

bool UBharatCrimeComponent::ServerInviteToCrew_Validate(APawn*) { return true; }
void UBharatCrimeComponent::ServerInviteToCrew_Implementation(APawn* Player)
{
	if (UBharatHeistSubsystem* Heists = GetWorld()->GetSubsystem<UBharatHeistSubsystem>())
	{
		Heists->Invite(Cast<ABharatCharacter>(GetOwner()), BharatGameplay::GetCharacterFrom(Player));
	}
}

bool UBharatCrimeComponent::ServerAnswerInvite_Validate(bool) { return true; }
void UBharatCrimeComponent::ServerAnswerInvite_Implementation(bool bAccept)
{
	if (UBharatHeistSubsystem* Heists = GetWorld()->GetSubsystem<UBharatHeistSubsystem>())
	{
		Heists->AnswerInvite(Cast<ABharatCharacter>(GetOwner()), bAccept);
	}
}

bool UBharatCrimeComponent::ServerStartHeist_Validate() { return true; }
void UBharatCrimeComponent::ServerStartHeist_Implementation()
{
	if (UBharatHeistSubsystem* Heists = GetWorld()->GetSubsystem<UBharatHeistSubsystem>())
	{
		Heists->StartHeist(Cast<ABharatCharacter>(GetOwner()));
	}
}

bool UBharatCrimeComponent::ServerLeaveCrew_Validate() { return true; }
void UBharatCrimeComponent::ServerLeaveCrew_Implementation()
{
	if (UBharatHeistSubsystem* Heists = GetWorld()->GetSubsystem<UBharatHeistSubsystem>())
	{
		Heists->RemoveMember(Cast<ABharatCharacter>(GetOwner()));
	}
}
