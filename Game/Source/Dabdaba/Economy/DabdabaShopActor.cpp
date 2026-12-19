// Copyright DABDABA. All rights reserved.

#include "Economy/DabdabaShopActor.h"

#include "Character/DabdabaCharacter.h"
#include "Combat/DabdabaCombatComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DabdabaCollision.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Law/DabdabaCrimeComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Law/DabdabaLawTypes.h"
#include "Net/UnrealNetwork.h"

#define LOCTEXT_NAMESPACE "DabdabaShop"

namespace
{
	const FDabdabaShopRow* FindShop(const UObject* WorldContext, FName ShopId)
	{
		const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(WorldContext);
		return Content ? Content->FindRow<FDabdabaShopRow>(DabdabaEconomyTables::Shops, ShopId) : nullptr;
	}

	FText RobberyText(dabdaba::rules::ERobberyCheck Check)
	{
		using dabdaba::rules::ERobberyCheck;
		switch (Check)
		{
		case ERobberyCheck::NotRobbable: return LOCTEXT("NotRobbable", "This shop keeps no cash worth taking.");
		case ERobberyCheck::InSafeZone: return LOCTEXT("SafeZone", "Not here. This is a safe zone.");
		case ERobberyCheck::NotArmed: return LOCTEXT("NotArmed", "The shopkeeper laughs at you.");
		case ERobberyCheck::AlreadyBeingRobbed: return LOCTEXT("Busy", "Somebody is already robbing this shop.");
		case ERobberyCheck::OnCooldown: return LOCTEXT("Cooldown", "The till is still empty from last time.");
		default: return FText::GetEmpty();
		}
	}
}

ADabdabaShopActor::ADabdabaShopActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 0.25f;
	bReplicates = true;
	Counter = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Counter"));
	Counter->SetCollisionProfileName(TEXT("BlockAll"));
	Counter->SetCollisionResponseToChannel(DabdabaCollision::Interaction, ECR_Block);
	RootComponent = Counter;
}

void ADabdabaShopActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADabdabaShopActor, RobberyEndsUnix);
}

bool ADabdabaShopActor::WantsToRob(const APawn* User) const
{
	const UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(User);
	const FDabdabaShopRow* Row = FindShop(this, ShopId);
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	return Combat && Combat->HasFirearmDrawn() && Row && Row->bRobbable && (!Law || !Law->IsInSafeZone(GetActorLocation()));
}

FText ADabdabaShopActor::GetInteractionLabel(APawn* User) const
{
	if (!CanInteract(User))
	{
		return FText::GetEmpty();
	}
	return WantsToRob(User) ? LOCTEXT("Rob", "Rob") : LOCTEXT("Buy", "Buy");
}

bool ADabdabaShopActor::CanInteract(APawn* User) const
{
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(User);
	return Character && !Character->IsDowned() && RobberyEndsUnix == 0 && FindShop(this, ShopId) != nullptr;
}

void ADabdabaShopActor::Interact(APawn* User)
{
	if (!CanInteract(User))
	{
		return;
	}
	if (WantsToRob(User))
	{
		if (UDabdabaCrimeComponent* Crime = UDabdabaCrimeComponent::Get(User))
		{
			Crime->ServerRobShop(this);
		}
		return;
	}
	if (UDabdabaEconomySubsystem* Economy = GetGameInstance() ? GetGameInstance()->GetSubsystem<UDabdabaEconomySubsystem>() : nullptr)
	{
		Economy->OnShopOpenRequested.Broadcast(ShopId);
	}
}

bool ADabdabaShopActor::TryStartRobbery(APawn* Robber, FText& OutReason)
{
	const FDabdabaShopRow* Row = FindShop(this, ShopId);
	UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	const UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(Robber);
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(Robber);
	const float MaxCm = FDabdabaTuning::Get(this, TEXT("robbery.max_distance_cm"));
	if (!HasAuthority() || !Row || !Law || !Character || Character->IsDowned() || FVector::Dist(Robber->GetActorLocation(), GetActorLocation()) > MaxCm)
	{
		OutReason = LOCTEXT("TooFar", "Stand at the counter.");
		return false;
	}
	dabdaba::rules::FRobberyFacts Facts;
	Facts.bShopRobbable = Row->bRobbable;
	Facts.bInSafeZone = Law->IsInSafeZone(GetActorLocation()) || Law->IsInSafeZone(Robber->GetActorLocation());
	Facts.bRobberHasFirearmDrawn = Combat && Combat->HasFirearmDrawn();
	Facts.bInProgress = RobberyEndsUnix > 0;
	Facts.LastRobbedUnix = static_cast<double>(LastRobbedUnix);
	Facts.NowUnix = static_cast<double>(DabdabaGameplay::NowUnix(this));
	Facts.CooldownS = FDabdabaTuning::Get(this, TEXT("robbery.shop_cooldown_s"));
	const dabdaba::rules::ERobberyCheck Check = dabdaba::rules::CheckShopRobbery(Facts);
	if (Check != dabdaba::rules::ERobberyCheck::Ok)
	{
		OutReason = RobberyText(Check);
		return false;
	}
	CurrentRobber = Robber;
	SecondsLeft = FDabdabaTuning::Get(this, TEXT("robbery.till_seconds"));
	RobberyEndsUnix = DabdabaGameplay::NowUnix(this) + FMath::CeilToInt64(SecondsLeft);
	SetActorTickEnabled(true);
	// The crime happens when the gun comes out, not when the money does: the silent alarm gives police time to come.
	Law->ReportCrime(Robber, TEXT("armed_robbery_shop"), GetActorLocation(), this);
	OnRobberyChanged.Broadcast(Robber, true);
	OutReason = LOCTEXT("Started", "Empty the till! Stay in the shop.");
	return true;
}

void ADabdabaShopActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || RobberyEndsUnix == 0)
	{
		return;
	}
	const ADabdabaCharacter* Robber = Cast<ADabdabaCharacter>(CurrentRobber.Get());
	const UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(Robber);
	const float MaxCm = FDabdabaTuning::Get(this, TEXT("robbery.max_distance_cm"));
	if (!Robber || Robber->IsDowned() || !Combat || !Combat->HasFirearmDrawn() || FVector::Dist(Robber->GetActorLocation(), GetActorLocation()) > MaxCm)
	{
		StopRobbery(false);
		return;
	}
	SecondsLeft -= DeltaSeconds;
	if (SecondsLeft <= 0.0)
	{
		StopRobbery(true);
	}
}

void ADabdabaShopActor::StopRobbery(bool bCompleted)
{
	APawn* Robber = CurrentRobber.Get();
	CurrentRobber.Reset();
	RobberyEndsUnix = 0;
	SetActorTickEnabled(false);
	OnRobberyChanged.Broadcast(Robber, false);
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Robber);
	if (!bCompleted || CharacterId.IsEmpty())
	{
		DabdabaGameplay::Notify(Robber, TEXT("Messages"), LOCTEXT("RobberyTitle", "Robbery"), LOCTEXT("Failed", "You left with nothing."));
		return;
	}
	LastRobbedUnix = DabdabaGameplay::NowUnix(this);
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(CharacterId);
	Payload->RemoveField(TEXT("character_id")); // this RPC takes a list, also for one robber
	TArray<TSharedPtr<FJsonValue>> Ids;
	Ids.Add(MakeShared<FJsonValueString>(CharacterId));
	Payload->SetArrayField(TEXT("character_ids"), Ids);
	Payload->SetStringField(TEXT("shop_id"), ShopId.ToString());
	Payload->SetStringField(TEXT("stage_completed"), TEXT("till"));
	TWeakObjectPtr<APawn> WeakRobber(Robber);
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_robbery_payout"), Payload, FDabdabaRpcComplete::CreateLambda([WeakRobber](const FDabdabaRpcResult& Result)
	{
		double Total = 0.0;
		const bool bPaid = Result.bOk && Result.Payload.IsValid() && Result.Payload->TryGetNumberField(TEXT("total"), Total);
		UE_CLOG(!bPaid, LogDabdabaEconomy, Warning, TEXT("srv_robbery_payout refused: %s"), *Result.Reason);
		DabdabaGameplay::Notify(WeakRobber.Get(), TEXT("Messages"), LOCTEXT("RobberyTitle", "Robbery"),
			bPaid ? FText::Format(LOCTEXT("Paid", "You took ₹{0} from the till."), FText::AsNumber(FMath::RoundToInt64(Total)))
			      : LOCTEXT("Empty", "The till was already empty."));
	}));
}

#undef LOCTEXT_NAMESPACE
