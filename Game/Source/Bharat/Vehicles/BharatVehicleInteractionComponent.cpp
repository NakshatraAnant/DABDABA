// Copyright [Working title]. All rights reserved.

#include "Vehicles/BharatVehicleInteractionComponent.h"

#include "Character/BharatCharacter.h"
#include "Core/BharatComponentInjection.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Law/BharatFactionComponent.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatJailSubsystem.h"
#include "Law/BharatTrafficLawSubsystem.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "Vehicles/BharatVehicleDamageComponent.h"
#include "Vehicles/BharatVehicleFuelComponent.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "Vehicles/BharatVehicleServicePoints.h"
#include "World/BharatWorldTypes.h"

#define LOCTEXT_NAMESPACE "BharatVehicleInteraction"

BHARAT_INJECT_COMPONENT(ABharatPlayerController, UBharatVehicleInteractionComponent, EBharatInjectWhere::Server);

namespace
{
	constexpr double ServiceRangeCm = 800.0;
	constexpr float StoppedKmh = 3.f;
	const FName FuelReward(TEXT("fuel_topup"));
}

UBharatVehicleInteractionComponent::UBharatVehicleInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UBharatVehicleInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	UBharatJailSubsystem* Jail = GetWorld()->GetSubsystem<UBharatJailSubsystem>();
	if (Jail && GetOwner()->HasAuthority())
	{
		Jail->OnOtherAdReward.AddUniqueDynamic(this, &UBharatVehicleInteractionComponent::HandleOtherAdReward);
	}
}

void UBharatVehicleInteractionComponent::HandleOtherAdReward(APawn* Pawn, FName RewardId)
{
	if (RewardId == FuelReward && Pawn && Pawn == GetCharacter())
	{
		++WaitingFuelRewards;
		ApplyFuelReward();
	}
}

void UBharatVehicleInteractionComponent::ServerCollectFuelReward_Implementation()
{
	ABharatCharacter* Character = GetCharacter();
	const FString CharacterId = BharatGameplay::GetCharacterId(Character);
	const UBharatJailSubsystem* Jail = GetWorld()->GetSubsystem<UBharatJailSubsystem>();
	// An inmate's rewards are collected by the jail, which also has to see the skipped minute.
	if (CharacterId.IsEmpty() || bCollectingReward || (Jail && Jail->IsJailed(Character)))
	{
		return;
	}
	const ABharatVehiclePawn* Vehicle = GetVehicle();
	if (!Vehicle || Vehicle->GetDriver() != Character)
	{
		bFuelRewardDue = true;
		Tell(LOCTEXT("FuelLater", "Your free fuel goes into the next vehicle you drive."));
		return;
	}
	if (Vehicle->GetFuel()->GetUnits() >= Vehicle->GetFuel()->GetTankUnits() - 1.f)
	{
		bFuelRewardDue = true;
		return;
	}
	bFuelRewardDue = false;
	bCollectingReward = true;
	BharatGameplay::CallServerRpc(this, TEXT("srv_ad_rewards_pending"), BharatGameplay::CharacterPayload(CharacterId), FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		bCollectingReward = false;
		const TArray<TSharedPtr<FJsonValue>>* Rewards = nullptr;
		if (!Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetArrayField(TEXT("rewards"), Rewards))
		{
			bFuelRewardDue = true;
			return;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Rewards)
		{
			const TSharedPtr<FJsonObject>* Reward = nullptr;
			FString RewardId;
			if (Value.IsValid() && Value->TryGetObject(Reward) && (*Reward)->TryGetStringField(TEXT("reward_id"), RewardId) && FName(*RewardId) == FuelReward)
			{
				++WaitingFuelRewards;
			}
		}
		ApplyFuelReward();
	}));
}

void UBharatVehicleInteractionComponent::ApplyFuelReward()
{
	ABharatVehiclePawn* Vehicle = GetVehicle();
	if (WaitingFuelRewards <= 0)
	{
		return;
	}
	if (!Vehicle || Vehicle->GetDriver() != GetCharacter())
	{
		Tell(LOCTEXT("FuelWaiting", "Your free fuel is waiting. Get into a vehicle to use it."));
		return;
	}
	UBharatVehicleFuelComponent* Tank = Vehicle->GetFuel();
	if (Tank->GetUnits() >= Tank->GetTankUnits() - 0.1f)
	{
		return;
	}
	--WaitingFuelRewards;
	Tank->SetUnits(Tank->GetUnits() + FBharatWorldStatics::GetSettings(this).AdFuelTopupUnits);
	Tell(LOCTEXT("FuelAdded", "Free fuel added to the tank."));
}

ABharatCharacter* UBharatVehicleInteractionComponent::GetCharacter() const
{
	const ABharatPlayerController* PC = Cast<ABharatPlayerController>(GetOwner());
	return PC ? PC->GetBharatCharacter() : nullptr;
}

ABharatVehiclePawn* UBharatVehicleInteractionComponent::GetVehicle() const
{
	const ABharatCharacter* Character = GetCharacter();
	return Character ? Cast<ABharatVehiclePawn>(Character->GetCurrentVehicle()) : nullptr;
}

bool UBharatVehicleInteractionComponent::IsNear(const AActor* Target, double RangeCm) const
{
	const ABharatCharacter* Character = GetCharacter();
	return IsValid(Target) && Character && !Character->IsDowned() && FVector::DistSquared(Character->GetActorLocation(), Target->GetActorLocation()) <= FMath::Square(RangeCm);
}

void UBharatVehicleInteractionComponent::ServerEnterVehicle_Implementation(ABharatVehiclePawn* Vehicle, int32 Seat)
{
	ABharatCharacter* Character = GetCharacter();
	if (!IsValid(Vehicle) || !Character)
	{
		return;
	}
	FText Reason;
	if (!Vehicle->EnterVehicle(Character, Seat, Reason))
	{
		Tell(Reason);
		return;
	}
	if (Vehicle->GetDriver() == Character && bFuelRewardDue)
	{
		ServerCollectFuelReward_Implementation();
	}
}

void UBharatVehicleInteractionComponent::ServerExitVehicle_Implementation()
{
	ABharatVehiclePawn* Vehicle = GetVehicle();
	if (Vehicle && !Vehicle->ExitVehicle(GetCharacter(), false))
	{
		Tell(LOCTEXT("SlowDown", "Slow down before you get out."));
	}
}

void UBharatVehicleInteractionComponent::ServerSetUpright_Implementation(ABharatVehiclePawn* Vehicle)
{
	if (IsValid(Vehicle))
	{
		Vehicle->SetUpright(GetCharacter());
	}
}

void UBharatVehicleInteractionComponent::ServerSetLocked_Implementation(ABharatVehiclePawn* Vehicle, bool bLocked)
{
	if (IsNear(Vehicle, 1500.0) && Vehicle->SetLocked(GetCharacter(), bLocked))
	{
		Tell(bLocked ? LOCTEXT("Locked", "Locked.") : LOCTEXT("Unlocked", "Unlocked."));
	}
}

void UBharatVehicleInteractionComponent::ServerRefuel_Implementation(ABharatFuelPump* Pump, ABharatVehiclePawn* Vehicle, float Units, bool bPayFromBank)
{
	if (!IsNear(Pump, ServiceRangeCm) || !IsValid(Vehicle) || FVector::Dist(Pump->GetActorLocation(), Vehicle->GetActorLocation()) > ServiceRangeCm)
	{
		Tell(LOCTEXT("AtPump", "Bring the vehicle to the pump."));
		return;
	}
	if (Vehicle->GetSpeedKmh() > StoppedKmh)
	{
		Tell(LOCTEXT("Stop", "Stop the vehicle first."));
		return;
	}
	if (!Pump->Sells(Vehicle->GetFuel()->GetFuelItem()))
	{
		Tell(LOCTEXT("WrongFuel", "This pump does not sell your vehicle's fuel."));
		return;
	}
	FText Reason;
	if (!Vehicle->GetFuel()->RequestRefuel(GetCharacter(), Units, bPayFromBank, Reason))
	{
		Tell(Reason);
	}
}

void UBharatVehicleInteractionComponent::ServerService_Implementation(ABharatVehicleServicePoint* Garage, ABharatVehiclePawn* Vehicle, const FString& ItemId, bool bPayFromBank)
{
	if (!IsNear(Garage, ServiceRangeCm) || !IsValid(Vehicle) || ItemId.Len() > 64 || Vehicle->GetSpeedKmh() > StoppedKmh
		|| FVector::Dist(Garage->GetActorLocation(), Vehicle->GetActorLocation()) > ServiceRangeCm)
	{
		Tell(LOCTEXT("AtGarage", "Bring the vehicle to the garage and stop."));
		return;
	}
	if (!Garage->Offers(ItemId))
	{
		Tell(LOCTEXT("NotOffered", "They do not do that here."));
		return;
	}
	FText Reason;
	if (!Vehicle->GetDamage()->RequestPaidRepair(GetCharacter(), ItemId, bPayFromBank, Reason))
	{
		Tell(Reason);
	}
}

bool UBharatVehicleInteractionComponent::IsExitClear(const ABharatVehicleServicePoint& Garage, const AActor* Ignore) const
{
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_Vehicle);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BharatGarageExit), false, Ignore);
	const FTransform Exit = Garage.GetExitTransform();
	return !GetWorld()->OverlapAnyTestByObjectType(Exit.GetLocation(), Exit.GetRotation(), Objects, FCollisionShape::MakeBox(FVector(250.0, 100.0, 60.0)), Params);
}

void UBharatVehicleInteractionComponent::ServerTakeOutVehicle_Implementation(ABharatVehicleServicePoint* Garage, const FString& VehicleId)
{
	const ABharatCharacter* Character = GetCharacter();
	const FString CharacterId = BharatGameplay::GetCharacterId(Character);
	if (bGaragePending || CharacterId.IsEmpty() || VehicleId.IsEmpty() || VehicleId.Len() > 64)
	{
		return;
	}
	if (!IsNear(Garage, ServiceRangeCm) || !Garage->bStoresVehicles || Character->GetCurrentVehicle() || Character->IsDowned())
	{
		Tell(LOCTEXT("AtGarageOnFoot", "Walk up to a garage to get your vehicle."));
		return;
	}
	ABharatVehiclePawn* Out = ABharatVehiclePawn::FindOwned(GetWorld(), VehicleId);
	if (Out && (Out->GetOwnerCharacterId() != CharacterId || Out->GetOccupantCount() > 0))
	{
		Tell(LOCTEXT("InUse", "Someone is in that vehicle. If it was stolen, report it to the police."));
		return;
	}
	if (!IsExitClear(*Garage, Out))
	{
		Tell(LOCTEXT("Blocked", "Something is blocking the garage exit."));
		return;
	}
	if (Out)
	{
		const FTransform Exit = Garage->GetExitTransform();
		Out->SetActorLocationAndRotation(Exit.GetLocation(), Exit.GetRotation(), false, nullptr, ETeleportType::ResetPhysics);
		Tell(LOCTEXT("Towed", "Your vehicle was towed here."));
		return;
	}
	bGaragePending = true;
	const TSharedRef<FJsonObject> Payload = BharatGameplay::CharacterPayload(CharacterId);
	Payload->SetStringField(TEXT("vehicle_id"), VehicleId);
	const TWeakObjectPtr<ABharatVehicleServicePoint> WeakGarage = Garage;
	BharatGameplay::CallServerRpc(this, TEXT("srv_vehicle_documents"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, WeakGarage, VehicleId](const FBharatRpcResult& Result)
	{
		bGaragePending = false;
		FinishTakeOut(WeakGarage.Get(), VehicleId, Result);
	}));
}

void UBharatVehicleInteractionComponent::FinishTakeOut(ABharatVehicleServicePoint* Garage, const FString& VehicleId, const FBharatRpcResult& Result)
{
	const FString CharacterId = BharatGameplay::GetCharacterId(GetCharacter());
	const TSharedPtr<FJsonObject>* Row = nullptr;
	bool bOwner = false;
	FString RowId;
	if (!Garage || CharacterId.IsEmpty() || !Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetObjectField(TEXT("vehicle"), Row)
		|| !(*Row)->TryGetStringField(TEXT("vehicle_row"), RowId) || !Result.Payload->TryGetBoolField(TEXT("driver_is_owner"), bOwner) || !bOwner)
	{
		Tell(LOCTEXT("GarageFailed", "The garage cannot find that vehicle right now."));
		return;
	}
	if (ABharatVehiclePawn::FindOwned(GetWorld(), VehicleId))
	{
		return;
	}
	if (!IsNear(Garage, ServiceRangeCm) || !IsExitClear(*Garage, nullptr))
	{
		Tell(LOCTEXT("Blocked", "Something is blocking the garage exit."));
		return;
	}
	// One vehicle per player on the streets keeps a full city within its vehicle budget.
	TArray<ABharatVehiclePawn*> Others;
	for (TActorIterator<ABharatVehiclePawn> It(GetWorld()); It; ++It)
	{
		if (It->GetOwnerCharacterId() == CharacterId && It->GetOccupantCount() == 0)
		{
			Others.Add(*It);
		}
	}
	for (ABharatVehiclePawn* Other : Others)
	{
		Other->Destroy();
	}
	ABharatVehiclePawn* Vehicle = ABharatVehiclePawn::SpawnVehicle(GetWorld(), FName(*RowId), VehicleId, Garage->GetExitTransform(), CharacterId);
	const TSharedPtr<FJsonObject>* Condition = nullptr;
	if (Vehicle && Result.Payload->TryGetObjectField(TEXT("condition"), Condition))
	{
		Vehicle->RestoreCondition(**Condition);
	}
}

void UBharatVehicleInteractionComponent::ServerStoreVehicle_Implementation(ABharatVehicleServicePoint* Garage, ABharatVehiclePawn* Vehicle)
{
	if (!IsNear(Garage, ServiceRangeCm) || !Garage->bStoresVehicles || !IsValid(Vehicle) || Vehicle->GetSpeedKmh() > StoppedKmh
		|| FVector::Dist(Garage->GetActorLocation(), Vehicle->GetActorLocation()) > ServiceRangeCm)
	{
		Tell(LOCTEXT("AtGarage", "Bring the vehicle to the garage and stop."));
		return;
	}
	const FString CharacterId = BharatGameplay::GetCharacterId(GetCharacter());
	if (CharacterId.IsEmpty() || Vehicle->GetOwnerCharacterId() != CharacterId || Vehicle->GetOccupantCount() > 0)
	{
		Tell(LOCTEXT("NotYours", "You can only park your own empty vehicle."));
		return;
	}
	// EndPlay saves its fuel and damage.
	Vehicle->Destroy();
	Tell(LOCTEXT("Parked", "Parked."));
}

void UBharatVehicleInteractionComponent::ServerCheckDocuments_Implementation(ABharatVehiclePawn* Vehicle)
{
	ABharatCharacter* Officer = GetCharacter();
	const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(Officer);
	if (!Faction || !Faction->IsPoliceOnDuty())
	{
		return;
	}
	if (!IsNear(Vehicle, 500.0) || !Vehicle->GetDriver() || Vehicle->GetDriver() == Officer || Vehicle->GetSpeedKmh() > StoppedKmh)
	{
		Tell(LOCTEXT("StopFirst", "Stop the vehicle and stand next to the driver."));
		return;
	}
	if (UBharatTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UBharatTrafficLawSubsystem>())
	{
		TrafficLaw->CheckDocuments(Officer, Vehicle);
	}
}

void UBharatVehicleInteractionComponent::ServerFineDriver_Implementation(ABharatVehiclePawn* Vehicle, FName OffenceId)
{
	UBharatTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UBharatTrafficLawSubsystem>();
	if (TrafficLaw && !TrafficLaw->FineSeenOffence(GetCharacter(), Vehicle, OffenceId))
	{
		Tell(LOCTEXT("NotSeen", "Nobody saw that offence, so you cannot fine it."));
	}
}

void UBharatVehicleInteractionComponent::ServerSetPhoneInUse_Implementation(bool bInUse)
{
	if (UBharatTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UBharatTrafficLawSubsystem>())
	{
		TrafficLaw->ReportPhoneUse(GetCharacter(), bInUse);
	}
}

void UBharatVehicleInteractionComponent::ShowDocuments(const FBharatVehicleDocuments& Documents, const FText& DriverName)
{
	ClientShowDocuments(Documents, DriverName);
}

void UBharatVehicleInteractionComponent::ClientShowDocuments_Implementation(const FBharatVehicleDocuments& Documents, const FText& DriverName)
{
	OnDocumentsShown.Broadcast(Documents, DriverName);
}

void UBharatVehicleInteractionComponent::Tell(const FText& Message)
{
	if (!Message.IsEmpty())
	{
		ClientTell(Message);
	}
}

void UBharatVehicleInteractionComponent::ClientTell_Implementation(const FText& Message)
{
	OnMessage.Broadcast(Message);
}

#undef LOCTEXT_NAMESPACE
