// Copyright DABDABA. All rights reserved.

#include "Law/DabdabaCrimeComponent.h"

#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaComponentInjection.h"
#include "Economy/DabdabaShopActor.h"
#include "Engine/World.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaHeistSubsystem.h"
#include "Net/UnrealNetwork.h"

DABDABA_INJECT_COMPONENT(ADabdabaCharacter, UDabdabaCrimeComponent, EDabdabaInjectWhere::Server);

UDabdabaCrimeComponent::UDabdabaCrimeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

UDabdabaCrimeComponent* UDabdabaCrimeComponent::Get(const AActor* Character)
{
	return Character ? Character->FindComponentByClass<UDabdabaCrimeComponent>() : nullptr;
}

void UDabdabaCrimeComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UDabdabaCrimeComponent, HeistView, COND_OwnerOnly);
}

void UDabdabaCrimeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const UWorld* World = GetWorld();
	const bool bServer = World && GetOwner() && GetOwner()->HasAuthority();
	if (UDabdabaHeistSubsystem* Heists = bServer ? World->GetSubsystem<UDabdabaHeistSubsystem>() : nullptr)
	{
		Heists->RemoveMember(Cast<ADabdabaCharacter>(GetOwner()));
	}
	Super::EndPlay(EndPlayReason);
}

void UDabdabaCrimeComponent::SetHeistView(const FDabdabaHeistView& View)
{
	HeistView = View;
	OnHeistViewChanged.Broadcast(HeistView);
}

void UDabdabaCrimeComponent::OnRep_HeistView()
{
	OnHeistViewChanged.Broadcast(HeistView);
}

void UDabdabaCrimeComponent::ClientHeistInvite_Implementation(const FText& LeaderName, FName HeistId)
{
	OnHeistInvite.Broadcast(LeaderName, HeistId);
}

// Every argument is an object reference, a name or a flag, so there is no malformed value to kick for; the subsystems
// check the meaning of each one.
bool UDabdabaCrimeComponent::ServerRobShop_Validate(ADabdabaShopActor*) { return true; }
void UDabdabaCrimeComponent::ServerRobShop_Implementation(ADabdabaShopActor* Shop)
{
	if (IsValid(Shop))
	{
		FText Reason;
		Shop->TryStartRobbery(Cast<APawn>(GetOwner()), Reason);
		DabdabaGameplay::Notify(GetOwner(), TEXT("Messages"), NSLOCTEXT("DabdabaShop", "RobberyTitle", "Robbery"), Reason);
	}
}

bool UDabdabaCrimeComponent::ServerPlanHeist_Validate(FName) { return true; }
void UDabdabaCrimeComponent::ServerPlanHeist_Implementation(FName HeistId)
{
	if (UDabdabaHeistSubsystem* Heists = GetWorld()->GetSubsystem<UDabdabaHeistSubsystem>())
	{
		Heists->PlanHeist(Cast<ADabdabaCharacter>(GetOwner()), HeistId);
	}
}

bool UDabdabaCrimeComponent::ServerInviteToCrew_Validate(APawn*) { return true; }
void UDabdabaCrimeComponent::ServerInviteToCrew_Implementation(APawn* Player)
{
	if (UDabdabaHeistSubsystem* Heists = GetWorld()->GetSubsystem<UDabdabaHeistSubsystem>())
	{
		Heists->Invite(Cast<ADabdabaCharacter>(GetOwner()), DabdabaGameplay::GetCharacterFrom(Player));
	}
}

bool UDabdabaCrimeComponent::ServerAnswerInvite_Validate(bool) { return true; }
void UDabdabaCrimeComponent::ServerAnswerInvite_Implementation(bool bAccept)
{
	if (UDabdabaHeistSubsystem* Heists = GetWorld()->GetSubsystem<UDabdabaHeistSubsystem>())
	{
		Heists->AnswerInvite(Cast<ADabdabaCharacter>(GetOwner()), bAccept);
	}
}

bool UDabdabaCrimeComponent::ServerStartHeist_Validate() { return true; }
void UDabdabaCrimeComponent::ServerStartHeist_Implementation()
{
	if (UDabdabaHeistSubsystem* Heists = GetWorld()->GetSubsystem<UDabdabaHeistSubsystem>())
	{
		Heists->StartHeist(Cast<ADabdabaCharacter>(GetOwner()));
	}
}

bool UDabdabaCrimeComponent::ServerLeaveCrew_Validate() { return true; }
void UDabdabaCrimeComponent::ServerLeaveCrew_Implementation()
{
	if (UDabdabaHeistSubsystem* Heists = GetWorld()->GetSubsystem<UDabdabaHeistSubsystem>())
	{
		Heists->RemoveMember(Cast<ADabdabaCharacter>(GetOwner()));
	}
}
