// Copyright [Working title]. All rights reserved.

#include "Vehicles/BharatVehicleFuelComponent.h"

#include "Character/BharatCharacter.h"
#include "Dom/JsonObject.h"
#include "Law/BharatGameplayHelpers.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "Net/UnrealNetwork.h"

#define LOCTEXT_NAMESPACE "BharatVehicleFuel"

UBharatVehicleFuelComponent::UBharatVehicleFuelComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UBharatVehicleFuelComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBharatVehicleFuelComponent, Units);
}

void UBharatVehicleFuelComponent::Configure(const FBharatVehicleRow& Row, const FBharatVehiclePhysicsRow& Physics, float StartFraction)
{
	Class = FBharatVehicleStatics::ClassFromId(Row.Class);
	TankUnits = Row.TankL;
	FuelItem = FBharatVehicleStatics::FuelItem(Row.Fuel);
	Model.EconomyKmPerUnit = Row.EconomyKmPerUnit;
	Model.MassKg = Row.MassKg;
	Model.IdleUnitsPerHour = Physics.IdleFuelPerHour;
	if (GetOwner()->HasAuthority())
	{
		SetUnits(TankUnits * FMath::Clamp(StartFraction, 0.f, 1.f));
	}
}

bool UBharatVehicleFuelComponent::IsReserve() const
{
	return bharat::rules::IsReserve(Units, TankUnits, FBharatVehicleStatics::ToRules(Class));
}

float UBharatVehicleFuelComponent::GetRangeKm() const
{
	return static_cast<float>(bharat::rules::RangeKm(Model, Units, Model.ReferencePayloadKg));
}

void UBharatVehicleFuelComponent::SetUnits(float NewUnits)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	ExactUnits = FMath::Clamp(static_cast<double>(NewUnits), 0.0, static_cast<double>(TankUnits));
	Units = static_cast<float>(ExactUnits);
	OnRep_Units();
}

void UBharatVehicleFuelComponent::Consume(float DistanceKm, float EngineLoad, float PayloadKg, float Seconds)
{
	if (!GetOwner()->HasAuthority() || ExactUnits <= 0.0)
	{
		return;
	}
	ExactUnits = FMath::Max(0.0, ExactUnits - bharat::rules::FuelUsed(Model, DistanceKm, EngineLoad, PayloadKg, Seconds));
	if (ExactUnits <= 0.0 || Units - ExactUnits >= TankUnits * 0.01)
	{
		Units = static_cast<float>(ExactUnits);
		OnRep_Units();
	}
}

bool UBharatVehicleFuelComponent::RequestRefuel(ABharatCharacter* Buyer, float RequestedUnits, bool bPayFromBank, FText& OutReason)
{
	const FString CharacterId = BharatGameplay::GetCharacterId(Buyer);
	if (!GetOwner()->HasAuthority() || CharacterId.IsEmpty() || !FMath::IsFinite(RequestedUnits))
	{
		OutReason = LOCTEXT("NotNow", "You cannot refuel right now.");
		return false;
	}
	if (bRefuelPending)
	{
		OutReason = LOCTEXT("Pending", "The pump is already running.");
		return false;
	}
	const int32 Quantity = bharat::rules::RefuelUnits(RequestedUnits, ExactUnits, TankUnits);
	if (Quantity <= 0)
	{
		OutReason = LOCTEXT("Full", "The tank is full.");
		return false;
	}
	bRefuelPending = true;
	const TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(CharacterId);
	Payload->SetStringField(TEXT("item_id"), FuelItem);
	Payload->SetNumberField(TEXT("quantity"), Quantity);
	Payload->SetStringField(TEXT("pay_from"), bPayFromBank ? TEXT("bank") : TEXT("cash"));
	Payload->SetStringField(TEXT("reason"), TEXT("fuel"));
	const TWeakObjectPtr<ABharatCharacter> WeakBuyer = Buyer;
	BharatGameplay::CallServerRpc(this, TEXT("srv_charge"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, Quantity, WeakBuyer](const FBharatRpcResult& Result)
	{
		bRefuelPending = false;
		if (!Result.bOk)
		{
			BharatGameplay::Notify(WeakBuyer.Get(), TEXT("bank"), LOCTEXT("PumpTitle", "Petrol pump"),
				Result.Reason == TEXT("insufficient_funds") ? LOCTEXT("Poor", "Not enough money for that much fuel.") : LOCTEXT("Failed", "The payment did not go through. You were not charged."));
			return;
		}
		SetUnits(static_cast<float>(ExactUnits + Quantity));
		if (ABharatVehiclePawn* Vehicle = Cast<ABharatVehiclePawn>(GetOwner()))
		{
			Vehicle->SaveCondition();
		}
		BharatGameplay::Notify(WeakBuyer.Get(), TEXT("bank"), LOCTEXT("PumpTitle", "Petrol pump"),
			FText::Format(LOCTEXT("Done", "Filled {0} {1}."), FText::AsNumber(Quantity), FuelItem == TEXT("fuel_cng_kg") ? LOCTEXT("Kg", "kg") : LOCTEXT("Litres", "litres")));
	}));
	return true;
}

void UBharatVehicleFuelComponent::OnRep_Units()
{
	OnFuelChanged.Broadcast(Units, IsReserve());
}

#undef LOCTEXT_NAMESPACE
