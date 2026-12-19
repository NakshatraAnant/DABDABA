// Copyright DABDABA. All rights reserved.

#include "Vehicles/DabdabaVehicleFuelComponent.h"

#include "Character/DabdabaCharacter.h"
#include "Dom/JsonObject.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "Net/UnrealNetwork.h"

#define LOCTEXT_NAMESPACE "DabdabaVehicleFuel"

UDabdabaVehicleFuelComponent::UDabdabaVehicleFuelComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDabdabaVehicleFuelComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaVehicleFuelComponent, Units);
}

void UDabdabaVehicleFuelComponent::Configure(const FDabdabaVehicleRow& Row, const FDabdabaVehiclePhysicsRow& Physics, float StartFraction)
{
	Class = FDabdabaVehicleStatics::ClassFromId(Row.Class);
	TankUnits = Row.TankL;
	FuelItem = FDabdabaVehicleStatics::FuelItem(Row.Fuel);
	Model.EconomyKmPerUnit = Row.EconomyKmPerUnit;
	Model.MassKg = Row.MassKg;
	Model.IdleUnitsPerHour = Physics.IdleFuelPerHour;
	if (GetOwner()->HasAuthority())
	{
		SetUnits(TankUnits * FMath::Clamp(StartFraction, 0.f, 1.f));
	}
}

bool UDabdabaVehicleFuelComponent::IsReserve() const
{
	return dabdaba::rules::IsReserve(Units, TankUnits, FDabdabaVehicleStatics::ToRules(Class));
}

float UDabdabaVehicleFuelComponent::GetRangeKm() const
{
	return static_cast<float>(dabdaba::rules::RangeKm(Model, Units, Model.ReferencePayloadKg));
}

void UDabdabaVehicleFuelComponent::SetUnits(float NewUnits)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	ExactUnits = FMath::Clamp(static_cast<double>(NewUnits), 0.0, static_cast<double>(TankUnits));
	Units = static_cast<float>(ExactUnits);
	OnRep_Units();
}

void UDabdabaVehicleFuelComponent::Consume(float DistanceKm, float EngineLoad, float PayloadKg, float Seconds)
{
	if (!GetOwner()->HasAuthority() || ExactUnits <= 0.0)
	{
		return;
	}
	ExactUnits = FMath::Max(0.0, ExactUnits - dabdaba::rules::FuelUsed(Model, DistanceKm, EngineLoad, PayloadKg, Seconds));
	if (ExactUnits <= 0.0 || Units - ExactUnits >= TankUnits * 0.01)
	{
		Units = static_cast<float>(ExactUnits);
		OnRep_Units();
	}
}

bool UDabdabaVehicleFuelComponent::RequestRefuel(ADabdabaCharacter* Buyer, float RequestedUnits, bool bPayFromBank, FText& OutReason)
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Buyer);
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
	const int32 Quantity = dabdaba::rules::RefuelUnits(RequestedUnits, ExactUnits, TankUnits);
	if (Quantity <= 0)
	{
		OutReason = LOCTEXT("Full", "The tank is full.");
		return false;
	}
	bRefuelPending = true;
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(CharacterId);
	Payload->SetStringField(TEXT("item_id"), FuelItem);
	Payload->SetNumberField(TEXT("quantity"), Quantity);
	Payload->SetStringField(TEXT("pay_from"), bPayFromBank ? TEXT("bank") : TEXT("cash"));
	Payload->SetStringField(TEXT("reason"), TEXT("fuel"));
	const TWeakObjectPtr<ADabdabaCharacter> WeakBuyer = Buyer;
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_charge"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, Quantity, WeakBuyer](const FDabdabaRpcResult& Result)
	{
		bRefuelPending = false;
		if (!Result.bOk)
		{
			DabdabaGameplay::Notify(WeakBuyer.Get(), TEXT("bank"), LOCTEXT("PumpTitle", "Petrol pump"),
				Result.Reason == TEXT("insufficient_funds") ? LOCTEXT("Poor", "Not enough money for that much fuel.") : LOCTEXT("Failed", "The payment did not go through. You were not charged."));
			return;
		}
		SetUnits(static_cast<float>(ExactUnits + Quantity));
		if (ADabdabaVehiclePawn* Vehicle = Cast<ADabdabaVehiclePawn>(GetOwner()))
		{
			Vehicle->SaveCondition();
		}
		DabdabaGameplay::Notify(WeakBuyer.Get(), TEXT("bank"), LOCTEXT("PumpTitle", "Petrol pump"),
			FText::Format(LOCTEXT("Done", "Filled {0} {1}."), FText::AsNumber(Quantity), FuelItem == TEXT("fuel_cng_kg") ? LOCTEXT("Kg", "kg") : LOCTEXT("Litres", "litres")));
	}));
	return true;
}

void UDabdabaVehicleFuelComponent::OnRep_Units()
{
	OnFuelChanged.Broadcast(Units, IsReserve());
}

#undef LOCTEXT_NAMESPACE
