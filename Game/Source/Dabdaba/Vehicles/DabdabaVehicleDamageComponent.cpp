// Copyright DABDABA. All rights reserved.

#include "Vehicles/DabdabaVehicleDamageComponent.h"

#include "Character/DabdabaCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "Net/UnrealNetwork.h"

#define LOCTEXT_NAMESPACE "DabdabaVehicleDamage"

namespace
{
	const TCHAR* const PanelNames[] = {TEXT("Front"), TEXT("Rear"), TEXT("Left"), TEXT("Right"), TEXT("Windscreen"), TEXT("Roof")};
	static_assert(UE_ARRAY_COUNT(PanelNames) == static_cast<int32>(EDabdabaVehiclePanel::MAX), "one name per panel");

	/** A panel below this health has lost its part. */
	constexpr float DetachHealth = 0.25f;
}

UDabdabaVehicleDamageComponent::UDabdabaVehicleDamageComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	Condition.Panels.Init(1.f, static_cast<int32>(EDabdabaVehiclePanel::MAX));
	Working = Condition;
}

void UDabdabaVehicleDamageComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaVehicleDamageComponent, Condition);
}

void UDabdabaVehicleDamageComponent::Configure(const FDabdabaVehicleRow& Row, const FDabdabaVehiclePhysicsRow& Physics, const FDabdabaBreakdownRow& Breakdowns)
{
	ServiceIntervalKm = Row.ServiceIntervalKm;
	ServiceItem = Row.ServiceItem;
	PanelRobustnessKmh = Physics.PanelRobustnessKmh;
	Rates.PuncturesPer1000Km = Breakdowns.PuncturesPer1000km;
	Rates.BatteryFailPerStart = Breakdowns.BatteryFailPerStart;
	Rates.EngineFailuresPer1000Km = Breakdowns.EngineFailuresPer1000km;
	Heat.HeatPerSecondFullLoad = Breakdowns.HeatPerSecondFullLoad;
	Heat.CoolingPerDegree = Breakdowns.CoolingPerDegree;
	Heat.ThermostatC = Breakdowns.ThermostatC;
	Heat.OverheatC = Breakdowns.OverheatC;
	Heat.bAirCooled = Physics.bAirCooled;
	TyreWearPerKm = Breakdowns.TyreWearPer1000km / 1000.f;
	BatteryWearPerKm = Breakdowns.BatteryWearPer1000km / 1000.f;
}

bool UDabdabaVehicleDamageComponent::Roll(double Probability) const
{
	return Probability > 0.0 && (RandomUnit ? RandomUnit() : FMath::FRand()) < Probability;
}

float UDabdabaVehicleDamageComponent::GetPowerFactor() const
{
	switch (Condition.Breakdown)
	{
	case EDabdabaBreakdown::None:
		return static_cast<float>(dabdaba::rules::EnginePowerFactor(Condition.Engine, Condition.EngineTemperatureC, Heat));
	case EDabdabaBreakdown::Puncture:
		// A flat tyre still limps to the next puncture shop.
		return 0.35f;
	default:
		return 0.f;
	}
}

void UDabdabaVehicleDamageComponent::PublishNow()
{
	Working.EngineTemperatureC = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(TemperatureC), 0, 255));
	const FDabdabaVehicleCondition Previous = Condition;
	Condition = Working;
	SecondsSincePublish = 0.f;
	OnRep_Condition(Previous);
}

void UDabdabaVehicleDamageComponent::Restore(const FDabdabaVehicleCondition& Saved)
{
	const auto Unit = [](float Value) { return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.f, 1.f) : 1.f; };
	for (int32 Index = 0; Index < Working.Panels.Num() && Index < Saved.Panels.Num(); ++Index)
	{
		Working.Panels[Index] = Unit(Saved.Panels[Index]);
	}
	Working.Engine = Unit(Saved.Engine);
	Working.Radiator = Unit(Saved.Radiator);
	Working.Battery = Unit(Saved.Battery);
	Working.TyreWear = Unit(Saved.TyreWear);
	Working.KmSinceService = FMath::IsFinite(Saved.KmSinceService) ? FMath::Max(0.f, Saved.KmSinceService) : 0.f;
	Working.DetachedParts = Saved.DetachedParts;
	const bool bLasts = Saved.Breakdown == EDabdabaBreakdown::Puncture || Saved.Breakdown == EDabdabaBreakdown::BatteryDead
		|| Saved.Breakdown == EDabdabaBreakdown::EngineFailure || Saved.Breakdown == EDabdabaBreakdown::Waterlogged;
	Working.Breakdown = bLasts ? Saved.Breakdown : EDabdabaBreakdown::None;
	PublishNow();
}

void UDabdabaVehicleDamageComponent::SetBreakdown(EDabdabaBreakdown NewBreakdown)
{
	if (GetOwner()->HasAuthority() && Working.Breakdown != NewBreakdown)
	{
		Working.Breakdown = NewBreakdown;
		PublishNow();
	}
}

void UDabdabaVehicleDamageComponent::ApplyCrash(const FDabdabaCrashInfo& Crash)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	auto Hit = [this, &Crash](EDabdabaVehiclePanel Panel, double Share)
	{
		float& Health = Working.Panels[static_cast<int32>(Panel)];
		Health = FMath::Clamp(Health - static_cast<float>(dabdaba::rules::ImpactHealthLoss(Crash.DeltaVKmh, Share, PanelRobustnessKmh)), 0.f, 1.f);
		if (Health < DetachHealth)
		{
			Working.DetachedParts |= 1 << static_cast<uint8>(Panel);
		}
	};
	Hit(Crash.Panel, 1.0);
	if (Crash.Panel == EDabdabaVehiclePanel::Front)
	{
		Hit(EDabdabaVehiclePanel::Windscreen, 0.5);
		Working.Radiator = FMath::Clamp(Working.Radiator - static_cast<float>(dabdaba::rules::ImpactHealthLoss(Crash.DeltaVKmh, 0.7, PanelRobustnessKmh)), 0.f, 1.f);
		Working.Engine = FMath::Clamp(Working.Engine - static_cast<float>(dabdaba::rules::ImpactHealthLoss(Crash.DeltaVKmh, 0.4, PanelRobustnessKmh)), 0.f, 1.f);
	}
	else
	{
		Working.Engine = FMath::Clamp(Working.Engine - static_cast<float>(dabdaba::rules::ImpactHealthLoss(Crash.DeltaVKmh, 0.15, PanelRobustnessKmh)), 0.f, 1.f);
	}
	if (Working.Engine <= 0.05f && Working.Breakdown == EDabdabaBreakdown::None)
	{
		Working.Breakdown = EDabdabaBreakdown::EngineFailure;
	}
	PublishNow();
}

void UDabdabaVehicleDamageComponent::Advance(float DistanceKm, float EngineLoad, float SpeedKmh, float Seconds, float AmbientC, float SurfacePunctureRisk, bool bEngineOn)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	Heat.AmbientC = AmbientC;
	dabdaba::rules::FEngineHeatParams Now = Heat;
	if (!bEngineOn)
	{
		// A stopped engine only cools.
		Now.HeatPerSecondFullLoad = 0.0;
	}
	TemperatureC = dabdaba::rules::EngineTemperatureStep(TemperatureC, Seconds, EngineLoad, SpeedKmh, Working.Radiator, Now);
	Working.KmSinceService += DistanceKm;
	Working.TyreWear = FMath::Min(1.f, Working.TyreWear + DistanceKm * TyreWearPerKm);
	Working.Battery = FMath::Max(0.f, Working.Battery - DistanceKm * BatteryWearPerKm);

	EDabdabaBreakdown NewBreakdown = Working.Breakdown;
	if (NewBreakdown == EDabdabaBreakdown::Overheated && TemperatureC < Heat.OverheatC - 25.0)
	{
		// It has cooled down at the roadside and starts again.
		NewBreakdown = EDabdabaBreakdown::None;
	}
	if (NewBreakdown == EDabdabaBreakdown::None)
	{
		const double Wear = dabdaba::rules::ServiceWear(Working.KmSinceService, ServiceIntervalKm);
		if (TemperatureC >= Heat.OverheatC)
		{
			NewBreakdown = EDabdabaBreakdown::Overheated;
			Working.Engine = FMath::Max(0.f, Working.Engine - 0.05f);
		}
		else if (Roll(dabdaba::rules::PunctureProbability(Rates, DistanceKm, Working.TyreWear, SurfacePunctureRisk)))
		{
			NewBreakdown = EDabdabaBreakdown::Puncture;
		}
		else if (Roll(dabdaba::rules::EngineFailureProbability(Rates, DistanceKm, Wear, Working.Engine)))
		{
			NewBreakdown = EDabdabaBreakdown::EngineFailure;
		}
	}
	SecondsSincePublish += Seconds;
	if (NewBreakdown != Working.Breakdown)
	{
		Working.Breakdown = NewBreakdown;
		PublishNow();
	}
	else if (SecondsSincePublish >= 5.f)
	{
		PublishNow();
	}
}

bool UDabdabaVehicleDamageComponent::TryStart()
{
	if (Working.Breakdown == EDabdabaBreakdown::None
		&& Roll(dabdaba::rules::BatteryFailureProbability(Rates, Working.Battery, dabdaba::rules::ServiceWear(Working.KmSinceService, ServiceIntervalKm))))
	{
		SetBreakdown(EDabdabaBreakdown::BatteryDead);
	}
	return Working.Breakdown == EDabdabaBreakdown::None || Working.Breakdown == EDabdabaBreakdown::Puncture;
}

void UDabdabaVehicleDamageComponent::NotifyWaterlogged()
{
	if (Working.Breakdown == EDabdabaBreakdown::None || Working.Breakdown == EDabdabaBreakdown::Puncture)
	{
		Working.Engine = FMath::Max(0.1f, Working.Engine - 0.1f);
		SetBreakdown(EDabdabaBreakdown::Waterlogged);
	}
}

bool UDabdabaVehicleDamageComponent::ApplyRepair(FName Kind)
{
	if (!GetOwner()->HasAuthority())
	{
		return false;
	}
	auto Clear = [this](std::initializer_list<EDabdabaBreakdown> Fixed)
	{
		for (EDabdabaBreakdown Breakdown : Fixed)
		{
			if (Working.Breakdown == Breakdown)
			{
				Working.Breakdown = EDabdabaBreakdown::None;
			}
		}
	};
	if (Kind == TEXT("puncture"))
	{
		Clear({EDabdabaBreakdown::Puncture});
	}
	else if (Kind == TEXT("battery"))
	{
		Working.Battery = 1.f;
		Clear({EDabdabaBreakdown::BatteryDead});
	}
	else if (Kind == TEXT("body_panel"))
	{
		Working.Panels.Init(1.f, static_cast<int32>(EDabdabaVehiclePanel::MAX));
		Working.DetachedParts = 0;
	}
	else if (Kind == TEXT("engine"))
	{
		Working.Engine = 1.f;
		Clear({EDabdabaBreakdown::EngineFailure, EDabdabaBreakdown::Waterlogged});
	}
	else if (Kind == TEXT("radiator"))
	{
		Working.Radiator = 1.f;
		TemperatureC = FMath::Min(TemperatureC, Heat.ThermostatC);
		Clear({EDabdabaBreakdown::Overheated});
	}
	else if (Kind == TEXT("full_service"))
	{
		Working.KmSinceService = 0.f;
		Working.TyreWear = 0.f;
		Working.Battery = FMath::Max(Working.Battery, 0.8f);
		Working.Engine = FMath::Max(Working.Engine, 0.9f);
		Working.Radiator = 1.f;
		TemperatureC = FMath::Min(TemperatureC, Heat.ThermostatC);
		Clear({EDabdabaBreakdown::EngineFailure, EDabdabaBreakdown::Waterlogged, EDabdabaBreakdown::Overheated, EDabdabaBreakdown::Puncture, EDabdabaBreakdown::BatteryDead});
	}
	else if (Kind == TEXT("tune"))
	{
		// A tune-up takes back half of the wear since the last service.
		Working.KmSinceService *= 0.5f;
	}
	else
	{
		UE_LOG(LogDabdabaVehicles, Warning, TEXT("Unknown repair '%s' on %s"), *Kind.ToString(), *GetNameSafe(GetOwner()));
		return false;
	}
	PublishNow();
	return true;
}

bool UDabdabaVehicleDamageComponent::RequestPaidRepair(ADabdabaCharacter* Buyer, const FString& ItemId, bool bPayFromBank, FText& OutReason)
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(Buyer);
	if (!GetOwner()->HasAuthority() || CharacterId.IsEmpty() || bPaymentPending)
	{
		OutReason = LOCTEXT("NotNow", "The garage is busy with this vehicle.");
		return false;
	}
	FName Kind;
	if (ItemId == ServiceItem)
	{
		Kind = TEXT("full_service");
	}
	else if (ItemId == TEXT("svc_puncture_repair") && Working.Breakdown == EDabdabaBreakdown::Puncture)
	{
		Kind = TEXT("puncture");
	}
	else if (ItemId == TEXT("svc_battery_replace"))
	{
		Kind = TEXT("battery");
	}
	else
	{
		OutReason = LOCTEXT("NotNeeded", "This vehicle does not need that.");
		return false;
	}
	bPaymentPending = true;
	const TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(CharacterId);
	Payload->SetStringField(TEXT("item_id"), ItemId);
	Payload->SetNumberField(TEXT("quantity"), 1);
	Payload->SetStringField(TEXT("pay_from"), bPayFromBank ? TEXT("bank") : TEXT("cash"));
	Payload->SetStringField(TEXT("reason"), TEXT("vehicle_service"));
	const TWeakObjectPtr<ADabdabaCharacter> WeakBuyer = Buyer;
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_charge"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, Kind, WeakBuyer](const FDabdabaRpcResult& Result)
	{
		bPaymentPending = false;
		if (Result.bOk)
		{
			ApplyRepair(Kind);
			if (Kind == TEXT("full_service"))
			{
				// The garage beats out the dents while it has the vehicle.
				ApplyRepair(TEXT("body_panel"));
			}
			if (ADabdabaVehiclePawn* Vehicle = Cast<ADabdabaVehiclePawn>(GetOwner()))
			{
				Vehicle->SaveCondition();
			}
		}
		DabdabaGameplay::Notify(WeakBuyer.Get(), TEXT("bank"), LOCTEXT("Garage", "Garage"),
			Result.bOk ? LOCTEXT("Done", "Your vehicle is ready.") : LOCTEXT("Failed", "The payment did not go through. You were not charged."));
	}));
	return true;
}

void UDabdabaVehicleDamageComponent::OnRep_Condition(const FDabdabaVehicleCondition& Previous)
{
	ApplyVisuals();
	OnConditionChanged.Broadcast(Condition);
	if (Previous.Breakdown != Condition.Breakdown)
	{
		OnBreakdown.Broadcast(Condition.Breakdown, Previous.Breakdown);
	}
}

void UDabdabaVehicleDamageComponent::ApplyVisuals() const
{
	USkeletalMeshComponent* Mesh = GetOwner() && GetNetMode() != NM_DedicatedServer ? GetOwner()->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	if (!Mesh || !Mesh->GetSkeletalMeshAsset())
	{
		return;
	}
	for (int32 Index = 0; Index < Condition.Panels.Num() && Index < static_cast<int32>(EDabdabaVehiclePanel::MAX); ++Index)
	{
		Mesh->SetMorphTarget(FName(*FString::Printf(TEXT("Dent_%s"), PanelNames[Index])), 1.f - Condition.Panels[Index]);
		const FName Bone(*FString::Printf(TEXT("Part_%s"), PanelNames[Index]));
		if (Mesh->GetBoneIndex(Bone) != INDEX_NONE)
		{
			if (Condition.IsDetached(static_cast<EDabdabaVehiclePanel>(Index)))
			{
				Mesh->HideBoneByName(Bone, PBO_None);
			}
			else
			{
				Mesh->UnHideBoneByName(Bone);
			}
		}
	}
}

#undef LOCTEXT_NAMESPACE
