// Copyright [Working title]. All rights reserved.

#include "Economy/BharatShopActor.h"

#include "Character/BharatCharacter.h"
#include "Combat/BharatCombatComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/BharatCollision.h"
#include "Core/BharatContentSubsystem.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Economy/BharatEconomyTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Law/BharatCrimeComponent.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatLawSubsystem.h"
#include "Law/BharatLawTypes.h"
#include "Net/UnrealNetwork.h"

#define LOCTEXT_NAMESPACE "BharatShop"

namespace
{
	const FBharatShopRow* FindShop(const UObject* WorldContext, FName ShopId)
	{
		const UBharatContentSubsystem* Content = BharatGameplay::GetContent(WorldContext);
		return Content ? Content->FindRow<FBharatShopRow>(BharatEconomyTables::Shops, ShopId) : nullptr;
	}

	FText RobberyText(bharat::rules::ERobberyCheck Check)
	{
		using bharat::rules::ERobberyCheck;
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

ABharatShopActor::ABharatShopActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 0.25f;
	bReplicates = true;
	Counter = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Counter"));
	Counter->SetCollisionProfileName(TEXT("BlockAll"));
	Counter->SetCollisionResponseToChannel(BharatCollision::Interaction, ECR_Block);
	RootComponent = Counter;
}

void ABharatShopActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatShopActor, RobberyEndsUnix);
}

bool ABharatShopActor::WantsToRob(const APawn* User) const
{
	const UBharatCombatComponent* Combat = UBharatCombatComponent::Get(User);
	const FBharatShopRow* Row = FindShop(this, ShopId);
	const UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	return Combat && Combat->HasFirearmDrawn() && Row && Row->bRobbable && (!Law || !Law->IsInSafeZone(GetActorLocation()));
}

FText ABharatShopActor::GetInteractionLabel(APawn* User) const
{
	if (!CanInteract(User))
	{
		return FText::GetEmpty();
	}
	return WantsToRob(User) ? LOCTEXT("Rob", "Rob") : LOCTEXT("Buy", "Buy");
}

bool ABharatShopActor::CanInteract(APawn* User) const
{
	const ABharatCharacter* Character = Cast<ABharatCharacter>(User);
	return Character && !Character->IsDowned() && RobberyEndsUnix == 0 && FindShop(this, ShopId) != nullptr;
}

void ABharatShopActor::Interact(APawn* User)
{
	if (!CanInteract(User))
	{
		return;
	}
	if (WantsToRob(User))
	{
		if (UBharatCrimeComponent* Crime = UBharatCrimeComponent::Get(User))
		{
			Crime->ServerRobShop(this);
		}
		return;
	}
	if (UBharatEconomySubsystem* Economy = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBharatEconomySubsystem>() : nullptr)
	{
		Economy->OnShopOpenRequested.Broadcast(ShopId);
	}
}

bool ABharatShopActor::TryStartRobbery(APawn* Robber, FText& OutReason)
{
	const FBharatShopRow* Row = FindShop(this, ShopId);
	UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	const UBharatCombatComponent* Combat = UBharatCombatComponent::Get(Robber);
	const ABharatCharacter* Character = Cast<ABharatCharacter>(Robber);
	const float MaxCm = FBharatTuning::Get(this, TEXT("robbery.max_distance_cm"));
	if (!HasAuthority() || !Row || !Law || !Character || Character->IsDowned() || FVector::Dist(Robber->GetActorLocation(), GetActorLocation()) > MaxCm)
	{
		OutReason = LOCTEXT("TooFar", "Stand at the counter.");
		return false;
	}
	bharat::rules::FRobberyFacts Facts;
	Facts.bShopRobbable = Row->bRobbable;
	Facts.bInSafeZone = Law->IsInSafeZone(GetActorLocation()) || Law->IsInSafeZone(Robber->GetActorLocation());
	Facts.bRobberHasFirearmDrawn = Combat && Combat->HasFirearmDrawn();
	Facts.bInProgress = RobberyEndsUnix > 0;
	Facts.LastRobbedUnix = static_cast<double>(LastRobbedUnix);
	Facts.NowUnix = static_cast<double>(BharatGameplay::NowUnix(this));
	Facts.CooldownS = FBharatTuning::Get(this, TEXT("robbery.shop_cooldown_s"));
	const bharat::rules::ERobberyCheck Check = bharat::rules::CheckShopRobbery(Facts);
	if (Check != bharat::rules::ERobberyCheck::Ok)
	{
		OutReason = RobberyText(Check);
		return false;
	}
	CurrentRobber = Robber;
	SecondsLeft = FBharatTuning::Get(this, TEXT("robbery.till_seconds"));
	RobberyEndsUnix = BharatGameplay::NowUnix(this) + FMath::CeilToInt64(SecondsLeft);
	SetActorTickEnabled(true);
	// The crime happens when the gun comes out, not when the money does: the silent alarm gives police time to come.
	Law->ReportCrime(Robber, TEXT("armed_robbery_shop"), GetActorLocation(), this);
	OnRobberyChanged.Broadcast(Robber, true);
	OutReason = LOCTEXT("Started", "Empty the till! Stay in the shop.");
	return true;
}

void ABharatShopActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || RobberyEndsUnix == 0)
	{
		return;
	}
	const ABharatCharacter* Robber = Cast<ABharatCharacter>(CurrentRobber.Get());
	const UBharatCombatComponent* Combat = UBharatCombatComponent::Get(Robber);
	const float MaxCm = FBharatTuning::Get(this, TEXT("robbery.max_distance_cm"));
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

void ABharatShopActor::StopRobbery(bool bCompleted)
{
	APawn* Robber = CurrentRobber.Get();
	CurrentRobber.Reset();
	RobberyEndsUnix = 0;
	SetActorTickEnabled(false);
	OnRobberyChanged.Broadcast(Robber, false);
	const FString CharacterId = BharatGameplay::GetCharacterId(Robber);
	if (!bCompleted || CharacterId.IsEmpty())
	{
		BharatGameplay::Notify(Robber, TEXT("Messages"), LOCTEXT("RobberyTitle", "Robbery"), LOCTEXT("Failed", "You left with nothing."));
		return;
	}
	LastRobbedUnix = BharatGameplay::NowUnix(this);
	const TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(CharacterId);
	Payload->RemoveField(TEXT("character_id")); // this RPC takes a list, also for one robber
	TArray<TSharedPtr<FJsonValue>> Ids;
	Ids.Add(MakeShared<FJsonValueString>(CharacterId));
	Payload->SetArrayField(TEXT("character_ids"), Ids);
	Payload->SetStringField(TEXT("shop_id"), ShopId.ToString());
	Payload->SetStringField(TEXT("stage_completed"), TEXT("till"));
	TWeakObjectPtr<APawn> WeakRobber(Robber);
	BharatGameplay::CallServerRpc(this, TEXT("srv_robbery_payout"), Payload, FBharatRpcComplete::CreateLambda([WeakRobber](const FBharatRpcResult& Result)
	{
		double Total = 0.0;
		const bool bPaid = Result.bOk && Result.Payload.IsValid() && Result.Payload->TryGetNumberField(TEXT("total"), Total);
		UE_CLOG(!bPaid, LogBharatEconomy, Warning, TEXT("srv_robbery_payout refused: %s"), *Result.Reason);
		BharatGameplay::Notify(WeakRobber.Get(), TEXT("Messages"), LOCTEXT("RobberyTitle", "Robbery"),
			bPaid ? FText::Format(LOCTEXT("Paid", "You took ₹{0} from the till."), FText::AsNumber(FMath::RoundToInt64(Total)))
			      : LOCTEXT("Empty", "The till was already empty."));
	}));
}

#undef LOCTEXT_NAMESPACE
