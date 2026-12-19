// Copyright DABDABA. All rights reserved.

#include "Vehicles/DabdabaVehicleInteractionComponent.h"

#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaComponentInjection.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Law/DabdabaFactionComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaJailSubsystem.h"
#include "Law/DabdabaTrafficLawSubsystem.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "Vehicles/DabdabaVehicleDamageComponent.h"
#include "Vehicles/DabdabaVehicleFuelComponent.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "Vehicles/DabdabaVehicleServicePoints.h"
#include "World/DabdabaWorldTypes.h"

#define LOCTEXT_NAMESPACE "DabdabaVehicleInteraction"

DABDABA_INJECT_COMPONENT(ADabdabaPlayerController, UDabdabaVehicleInteractionComponent, EDabdabaInjectWhere::Server);

namespace
{
	constexpr double ServiceRangeCm = 800.0;
	constexpr float StoppedKmh = 3.f;
	const FName FuelReward(TEXT("fuel_topup"));
}

UDabdabaVehicleInteractionComponent::UDabdabaVehicleInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDabdabaVehicleInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	UDabdabaJailSubsystem* Jail = GetWorld()->GetSubsystem<UDabdabaJailSubsystem>();
	if (Jail && GetOwner()->HasAuthority())
	{
		Jail->OnOtherAdReward.AddUniqueDynamic(this, &UDabdabaVehicleInteractionComponent::HandleOtherAdReward);
	}
}

void UDabdabaVehicleInteractionComponent::HandleOtherAdReward(APawn* Pawn, FName RewardId)
{
	if (RewardId == FuelReward && Pawn && Pawn == GetCharacter())
	{
		++WaitingFuelRewards;
		ApplyFuelReward();
	}
}

void UDabdabaVehicleInteractionComponent::ServerCollectFuelReward_Implementation()
{
	ADabdabaCharacter* Character = GetCharacter();
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Character);
	const UDabdabaJailSubsystem* Jail = GetWorld()->GetSubsystem<UDabdabaJailSubsystem>();
	// An inmate's rewards are collected by the jail, which also has to see the skipped minute.
	if (CharacterId.IsEmpty() || bCollectingReward || (Jail && Jail->IsJailed(Character)))
	{
		return;
	}
	const ADabdabaVehiclePawn* Vehicle = GetVehicle();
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
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_ad_rewards_pending"), DabdabaGameplay::CharacterPayload(CharacterId), FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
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

void UDabdabaVehicleInteractionComponent::ApplyFuelReward()
{
	ADabdabaVehiclePawn* Vehicle = GetVehicle();
	if (WaitingFuelRewards <= 0)
	{
		return;
	}
	if (!Vehicle || Vehicle->GetDriver() != GetCharacter())
	{
		Tell(LOCTEXT("FuelWaiting", "Your free fuel is waiting. Get into a vehicle to use it."));
		return;
	}
	UDabdabaVehicleFuelComponent* Tank = Vehicle->GetFuel();
	if (Tank->GetUnits() >= Tank->GetTankUnits() - 0.1f)
	{
		return;
	}
	--WaitingFuelRewards;
	Tank->SetUnits(Tank->GetUnits() + FDabdabaWorldStatics::GetSettings(this).AdFuelTopupUnits);
	Tell(LOCTEXT("FuelAdded", "Free fuel added to the tank."));
}

ADabdabaCharacter* UDabdabaVehicleInteractionComponent::GetCharacter() const
{
	const ADabdabaPlayerController* PC = Cast<ADabdabaPlayerController>(GetOwner());
	return PC ? PC->GetDabdabaCharacter() : nullptr;
}

ADabdabaVehiclePawn* UDabdabaVehicleInteractionComponent::GetVehicle() const
{
	const ADabdabaCharacter* Character = GetCharacter();
	return Character ? Cast<ADabdabaVehiclePawn>(Character->GetCurrentVehicle()) : nullptr;
}

bool UDabdabaVehicleInteractionComponent::IsNear(const AActor* Target, double RangeCm) const
{
	const ADabdabaCharacter* Character = GetCharacter();
	return IsValid(Target) && Character && !Character->IsDowned() && FVector::DistSquared(Character->GetActorLocation(), Target->GetActorLocation()) <= FMath::Square(RangeCm);
}

void UDabdabaVehicleInteractionComponent::ServerEnterVehicle_Implementation(ADabdabaVehiclePawn* Vehicle, int32 Seat)
{
	ADabdabaCharacter* Character = GetCharacter();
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

void UDabdabaVehicleInteractionComponent::ServerExitVehicle_Implementation()
{
	ADabdabaVehiclePawn* Vehicle = GetVehicle();
	if (Vehicle && !Vehicle->ExitVehicle(GetCharacter(), false))
	{
		Tell(LOCTEXT("SlowDown", "Slow down before you get out."));
	}
}

void UDabdabaVehicleInteractionComponent::ServerSetUpright_Implementation(ADabdabaVehiclePawn* Vehicle)
{
	if (IsValid(Vehicle))
	{
		Vehicle->SetUpright(GetCharacter());
	}
}

void UDabdabaVehicleInteractionComponent::ServerSetLocked_Implementation(ADabdabaVehiclePawn* Vehicle, bool bLocked)
{
	if (IsNear(Vehicle, 1500.0) && Vehicle->SetLocked(GetCharacter(), bLocked))
	{
		Tell(bLocked ? LOCTEXT("Locked", "Locked.") : LOCTEXT("Unlocked", "Unlocked."));
	}
}

void UDabdabaVehicleInteractionComponent::ServerRefuel_Implementation(ADabdabaFuelPump* Pump, ADabdabaVehiclePawn* Vehicle, float Units, bool bPayFromBank)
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

void UDabdabaVehicleInteractionComponent::ServerService_Implementation(ADabdabaVehicleServicePoint* Garage, ADabdabaVehiclePawn* Vehicle, const FString& ItemId, bool bPayFromBank)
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

bool UDabdabaVehicleInteractionComponent::IsExitClear(const ADabdabaVehicleServicePoint& Garage, const AActor* Ignore) const
{
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_Vehicle);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaGarageExit), false, Ignore);
	const FTransform Exit = Garage.GetExitTransform();
	return !GetWorld()->OverlapAnyTestByObjectType(Exit.GetLocation(), Exit.GetRotation(), Objects, FCollisionShape::MakeBox(FVector(250.0, 100.0, 60.0)), Params);
}

void UDabdabaVehicleInteractionComponent::ServerTakeOutVehicle_Implementation(ADabdabaVehicleServicePoint* Garage, const FString& VehicleId)
{
	const ADabdabaCharacter* Character = GetCharacter();
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Character);
	if (bGaragePending || CharacterId.IsEmpty() || VehicleId.IsEmpty() || VehicleId.Len() > 64)
	{
		return;
	}
	if (!IsNear(Garage, ServiceRangeCm) || !Garage->bStoresVehicles || Character->GetCurrentVehicle() || Character->IsDowned())
	{
		Tell(LOCTEXT("AtGarageOnFoot", "Walk up to a garage to get your vehicle."));
		return;
	}
	ADabdabaVehiclePawn* Out = ADabdabaVehiclePawn::FindOwned(GetWorld(), VehicleId);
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
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(CharacterId);
	Payload->SetStringField(TEXT("vehicle_id"), VehicleId);
	const TWeakObjectPtr<ADabdabaVehicleServicePoint> WeakGarage = Garage;
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_vehicle_documents"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, WeakGarage, VehicleId](const FDabdabaRpcResult& Result)
	{
		bGaragePending = false;
		FinishTakeOut(WeakGarage.Get(), VehicleId, Result);
	}));
}

void UDabdabaVehicleInteractionComponent::FinishTakeOut(ADabdabaVehicleServicePoint* Garage, const FString& VehicleId, const FDabdabaRpcResult& Result)
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(GetCharacter());
	const TSharedPtr<FJsonObject>* Row = nullptr;
	bool bOwner = false;
	FString RowId;
	if (!Garage || CharacterId.IsEmpty() || !Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetObjectField(TEXT("vehicle"), Row)
		|| !(*Row)->TryGetStringField(TEXT("vehicle_row"), RowId) || !Result.Payload->TryGetBoolField(TEXT("driver_is_owner"), bOwner) || !bOwner)
	{
		Tell(LOCTEXT("GarageFailed", "The garage cannot find that vehicle right now."));
		return;
	}
	if (ADabdabaVehiclePawn::FindOwned(GetWorld(), VehicleId))
	{
		return;
	}
	if (!IsNear(Garage, ServiceRangeCm) || !IsExitClear(*Garage, nullptr))
	{
		Tell(LOCTEXT("Blocked", "Something is blocking the garage exit."));
		return;
	}
	// One vehicle per player on the streets keeps a full city within its vehicle budget.
	TArray<ADabdabaVehiclePawn*> Others;
	for (TActorIterator<ADabdabaVehiclePawn> It(GetWorld()); It; ++It)
	{
		if (It->GetOwnerCharacterId() == CharacterId && It->GetOccupantCount() == 0)
		{
			Others.Add(*It);
		}
	}
	for (ADabdabaVehiclePawn* Other : Others)
	{
		Other->Destroy();
	}
	ADabdabaVehiclePawn* Vehicle = ADabdabaVehiclePawn::SpawnVehicle(GetWorld(), FName(*RowId), VehicleId, Garage->GetExitTransform(), CharacterId);
	const TSharedPtr<FJsonObject>* Condition = nullptr;
	if (Vehicle && Result.Payload->TryGetObjectField(TEXT("condition"), Condition))
	{
		Vehicle->RestoreCondition(**Condition);
	}
}

void UDabdabaVehicleInteractionComponent::ServerStoreVehicle_Implementation(ADabdabaVehicleServicePoint* Garage, ADabdabaVehiclePawn* Vehicle)
{
	if (!IsNear(Garage, ServiceRangeCm) || !Garage->bStoresVehicles || !IsValid(Vehicle) || Vehicle->GetSpeedKmh() > StoppedKmh
		|| FVector::Dist(Garage->GetActorLocation(), Vehicle->GetActorLocation()) > ServiceRangeCm)
	{
		Tell(LOCTEXT("AtGarage", "Bring the vehicle to the garage and stop."));
		return;
	}
	const FString CharacterId = DabdabaGameplay::GetCharacterId(GetCharacter());
	if (CharacterId.IsEmpty() || Vehicle->GetOwnerCharacterId() != CharacterId || Vehicle->GetOccupantCount() > 0)
	{
		Tell(LOCTEXT("NotYours", "You can only park your own empty vehicle."));
		return;
	}
	// EndPlay saves its fuel and damage.
	Vehicle->Destroy();
	Tell(LOCTEXT("Parked", "Parked."));
}

void UDabdabaVehicleInteractionComponent::ServerCheckDocuments_Implementation(ADabdabaVehiclePawn* Vehicle)
{
	ADabdabaCharacter* Officer = GetCharacter();
	const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(Officer);
	if (!Faction || !Faction->IsPoliceOnDuty())
	{
		return;
	}
	if (!IsNear(Vehicle, 500.0) || !Vehicle->GetDriver() || Vehicle->GetDriver() == Officer || Vehicle->GetSpeedKmh() > StoppedKmh)
	{
		Tell(LOCTEXT("StopFirst", "Stop the vehicle and stand next to the driver."));
		return;
	}
	if (UDabdabaTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UDabdabaTrafficLawSubsystem>())
	{
		TrafficLaw->CheckDocuments(Officer, Vehicle);
	}
}

void UDabdabaVehicleInteractionComponent::ServerFineDriver_Implementation(ADabdabaVehiclePawn* Vehicle, FName OffenceId)
{
	UDabdabaTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UDabdabaTrafficLawSubsystem>();
	if (TrafficLaw && !TrafficLaw->FineSeenOffence(GetCharacter(), Vehicle, OffenceId))
	{
		Tell(LOCTEXT("NotSeen", "Nobody saw that offence, so you cannot fine it."));
	}
}

void UDabdabaVehicleInteractionComponent::ServerSetPhoneInUse_Implementation(bool bInUse)
{
	if (UDabdabaTrafficLawSubsystem* TrafficLaw = GetWorld()->GetSubsystem<UDabdabaTrafficLawSubsystem>())
	{
		TrafficLaw->ReportPhoneUse(GetCharacter(), bInUse);
	}
}

void UDabdabaVehicleInteractionComponent::ShowDocuments(const FDabdabaVehicleDocuments& Documents, const FText& DriverName)
{
	ClientShowDocuments(Documents, DriverName);
}

void UDabdabaVehicleInteractionComponent::ClientShowDocuments_Implementation(const FDabdabaVehicleDocuments& Documents, const FText& DriverName)
{
	OnDocumentsShown.Broadcast(Documents, DriverName);
}

void UDabdabaVehicleInteractionComponent::Tell(const FText& Message)
{
	if (!Message.IsEmpty())
	{
		ClientTell(Message);
	}
}

void UDabdabaVehicleInteractionComponent::ClientTell_Implementation(const FText& Message)
{
	OnMessage.Broadcast(Message);
}

#undef LOCTEXT_NAMESPACE
