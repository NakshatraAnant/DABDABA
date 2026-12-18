// Copyright [Working title]. All rights reserved.

#include "Vehicles/BharatVehicleDamageComponent.h"

#include "Character/BharatCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Law/BharatGameplayHelpers.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "Net/UnrealNetwork.h"

#define LOCTEXT_NAMESPACE "BharatVehicleDamage"

namespace
{
	const TCHAR* const PanelNames[] = {TEXT("Front"), TEXT("Rear"), TEXT("Left"), TEXT("Right"), TEXT("Windscreen"), TEXT("Roof")};
	static_assert(UE_ARRAY_COUNT(PanelNames) == static_cast<int32>(EBharatVehiclePanel::MAX), "one name per panel");

	/** A panel below this health has lost its part. */
	constexpr float DetachHealth = 0.25f;
}

UBharatVehicleDamageComponent::UBharatVehicleDamageComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
	Condition.Panels.Init(1.f, static_cast<int32>(EBharatVehiclePanel::MAX));
	Working = Condition;
}

void UBharatVehicleDamageComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBharatVehicleDamageComponent, Condition);
}

void UBharatVehicleDamageComponent::Configure(const FBharatVehicleRow& Row, const FBharatVehiclePhysicsRow& Physics, const FBharatBreakdownRow& Breakdowns)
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

bool UBharatVehicleDamageComponent::Roll(double Probability) const
{
	return Probability > 0.0 && (RandomUnit ? RandomUnit() : FMath::FRand()) < Probability;
}

float UBharatVehicleDamageComponent::GetPowerFactor() const
{
	switch (Condition.Breakdown)
	{
	case EBharatBreakdown::None:
		return static_cast<float>(bharat::rules::EnginePowerFactor(Condition.Engine, Condition.EngineTemperatureC, Heat));
	case EBharatBreakdown::Puncture:
		// A flat tyre still limps to the next puncture shop.
		return 0.35f;
	default:
		return 0.f;
	}
}

void UBharatVehicleDamageComponent::PublishNow()
{
	Working.EngineTemperatureC = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(TemperatureC), 0, 255));
	const FBharatVehicleCondition Previous = Condition;
	Condition = Working;
	SecondsSincePublish = 0.f;
	OnRep_Condition(Previous);
}

void UBharatVehicleDamageComponent::Restore(const FBharatVehicleCondition& Saved)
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
	const bool bLasts = Saved.Breakdown == EBharatBreakdown::Puncture || Saved.Breakdown == EBharatBreakdown::BatteryDead
		|| Saved.Breakdown == EBharatBreakdown::EngineFailure || Saved.Breakdown == EBharatBreakdown::Waterlogged;
	Working.Breakdown = bLasts ? Saved.Breakdown : EBharatBreakdown::None;
	PublishNow();
}

void UBharatVehicleDamageComponent::SetBreakdown(EBharatBreakdown NewBreakdown)
{
	if (GetOwner()->HasAuthority() && Working.Breakdown != NewBreakdown)
	{
		Working.Breakdown = NewBreakdown;
		PublishNow();
	}
}

void UBharatVehicleDamageComponent::ApplyCrash(const FBharatCrashInfo& Crash)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	auto Hit = [this, &Crash](EBharatVehiclePanel Panel, double Share)
	{
		float& Health = Working.Panels[static_cast<int32>(Panel)];
		Health = FMath::Clamp(Health - static_cast<float>(bharat::rules::ImpactHealthLoss(Crash.DeltaVKmh, Share, PanelRobustnessKmh)), 0.f, 1.f);
		if (Health < DetachHealth)
		{
			Working.DetachedParts |= 1 << static_cast<uint8>(Panel);
		}
	};
	Hit(Crash.Panel, 1.0);
	if (Crash.Panel == EBharatVehiclePanel::Front)
	{
		Hit(EBharatVehiclePanel::Windscreen, 0.5);
		Working.Radiator = FMath::Clamp(Working.Radiator - static_cast<float>(bharat::rules::ImpactHealthLoss(Crash.DeltaVKmh, 0.7, PanelRobustnessKmh)), 0.f, 1.f);
		Working.Engine = FMath::Clamp(Working.Engine - static_cast<float>(bharat::rules::ImpactHealthLoss(Crash.DeltaVKmh, 0.4, PanelRobustnessKmh)), 0.f, 1.f);
	}
	else
	{
		Working.Engine = FMath::Clamp(Working.Engine - static_cast<float>(bharat::rules::ImpactHealthLoss(Crash.DeltaVKmh, 0.15, PanelRobustnessKmh)), 0.f, 1.f);
	}
	if (Working.Engine <= 0.05f && Working.Breakdown == EBharatBreakdown::None)
	{
		Working.Breakdown = EBharatBreakdown::EngineFailure;
	}
	PublishNow();
}

void UBharatVehicleDamageComponent::Advance(float DistanceKm, float EngineLoad, float SpeedKmh, float Seconds, float AmbientC, float SurfacePunctureRisk, bool bEngineOn)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	Heat.AmbientC = AmbientC;
	bharat::rules::FEngineHeatParams Now = Heat;
	if (!bEngineOn)
	{
		// A stopped engine only cools.
		Now.HeatPerSecondFullLoad = 0.0;
	}
	TemperatureC = bharat::rules::EngineTemperatureStep(TemperatureC, Seconds, EngineLoad, SpeedKmh, Working.Radiator, Now);
	Working.KmSinceService += DistanceKm;
	Working.TyreWear = FMath::Min(1.f, Working.TyreWear + DistanceKm * TyreWearPerKm);
	Working.Battery = FMath::Max(0.f, Working.Battery - DistanceKm * BatteryWearPerKm);

	EBharatBreakdown NewBreakdown = Working.Breakdown;
	if (NewBreakdown == EBharatBreakdown::Overheated && TemperatureC < Heat.OverheatC - 25.0)
	{
		// It has cooled down at the roadside and starts again.
		NewBreakdown = EBharatBreakdown::None;
	}
	if (NewBreakdown == EBharatBreakdown::None)
	{
		const double Wear = bharat::rules::ServiceWear(Working.KmSinceService, ServiceIntervalKm);
		if (TemperatureC >= Heat.OverheatC)
		{
			NewBreakdown = EBharatBreakdown::Overheated;
			Working.Engine = FMath::Max(0.f, Working.Engine - 0.05f);
		}
		else if (Roll(bharat::rules::PunctureProbability(Rates, DistanceKm, Working.TyreWear, SurfacePunctureRisk)))
		{
			NewBreakdown = EBharatBreakdown::Puncture;
		}
		else if (Roll(bharat::rules::EngineFailureProbability(Rates, DistanceKm, Wear, Working.Engine)))
		{
			NewBreakdown = EBharatBreakdown::EngineFailure;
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

bool UBharatVehicleDamageComponent::TryStart()
{
	if (Working.Breakdown == EBharatBreakdown::None
		&& Roll(bharat::rules::BatteryFailureProbability(Rates, Working.Battery, bharat::rules::ServiceWear(Working.KmSinceService, ServiceIntervalKm))))
	{
		SetBreakdown(EBharatBreakdown::BatteryDead);
	}
	return Working.Breakdown == EBharatBreakdown::None || Working.Breakdown == EBharatBreakdown::Puncture;
}

void UBharatVehicleDamageComponent::NotifyWaterlogged()
{
	if (Working.Breakdown == EBharatBreakdown::None || Working.Breakdown == EBharatBreakdown::Puncture)
	{
		Working.Engine = FMath::Max(0.1f, Working.Engine - 0.1f);
		SetBreakdown(EBharatBreakdown::Waterlogged);
	}
}

bool UBharatVehicleDamageComponent::ApplyRepair(FName Kind)
{
	if (!GetOwner()->HasAuthority())
	{
		return false;
	}
	auto Clear = [this](std::initializer_list<EBharatBreakdown> Fixed)
	{
		for (EBharatBreakdown Breakdown : Fixed)
		{
			if (Working.Breakdown == Breakdown)
			{
				Working.Breakdown = EBharatBreakdown::None;
			}
		}
	};
	if (Kind == TEXT("puncture"))
	{
		Clear({EBharatBreakdown::Puncture});
	}
	else if (Kind == TEXT("battery"))
	{
		Working.Battery = 1.f;
		Clear({EBharatBreakdown::BatteryDead});
	}
	else if (Kind == TEXT("body_panel"))
	{
		Working.Panels.Init(1.f, static_cast<int32>(EBharatVehiclePanel::MAX));
		Working.DetachedParts = 0;
	}
	else if (Kind == TEXT("engine"))
	{
		Working.Engine = 1.f;
		Clear({EBharatBreakdown::EngineFailure, EBharatBreakdown::Waterlogged});
	}
	else if (Kind == TEXT("radiator"))
	{
		Working.Radiator = 1.f;
		TemperatureC = FMath::Min(TemperatureC, Heat.ThermostatC);
		Clear({EBharatBreakdown::Overheated});
	}
	else if (Kind == TEXT("full_service"))
	{
		Working.KmSinceService = 0.f;
		Working.TyreWear = 0.f;
		Working.Battery = FMath::Max(Working.Battery, 0.8f);
		Working.Engine = FMath::Max(Working.Engine, 0.9f);
		Working.Radiator = 1.f;
		TemperatureC = FMath::Min(TemperatureC, Heat.ThermostatC);
		Clear({EBharatBreakdown::EngineFailure, EBharatBreakdown::Waterlogged, EBharatBreakdown::Overheated, EBharatBreakdown::Puncture, EBharatBreakdown::BatteryDead});
	}
	else if (Kind == TEXT("tune"))
	{
		// A tune-up takes back half of the wear since the last service.
		Working.KmSinceService *= 0.5f;
	}
	else
	{
		UE_LOG(LogBharatVehicles, Warning, TEXT("Unknown repair '%s' on %s"), *Kind.ToString(), *GetNameSafe(GetOwner()));
		return false;
	}
	PublishNow();
	return true;
}

bool UBharatVehicleDamageComponent::RequestPaidRepair(ABharatCharacter* Buyer, const FString& ItemId, bool bPayFromBank, FText& OutReason)
{
	const FString CharacterId = BharatGameplay::GetCharacterId(Buyer);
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
	else if (ItemId == TEXT("svc_puncture_repair") && Working.Breakdown == EBharatBreakdown::Puncture)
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
	const TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(CharacterId);
	Payload->SetStringField(TEXT("item_id"), ItemId);
	Payload->SetNumberField(TEXT("quantity"), 1);
	Payload->SetStringField(TEXT("pay_from"), bPayFromBank ? TEXT("bank") : TEXT("cash"));
	Payload->SetStringField(TEXT("reason"), TEXT("vehicle_service"));
	const TWeakObjectPtr<ABharatCharacter> WeakBuyer = Buyer;
	BharatGameplay::CallServerRpc(this, TEXT("srv_charge"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, Kind, WeakBuyer](const FBharatRpcResult& Result)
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
			if (ABharatVehiclePawn* Vehicle = Cast<ABharatVehiclePawn>(GetOwner()))
			{
				Vehicle->SaveCondition();
			}
		}
		BharatGameplay::Notify(WeakBuyer.Get(), TEXT("bank"), LOCTEXT("Garage", "Garage"),
			Result.bOk ? LOCTEXT("Done", "Your vehicle is ready.") : LOCTEXT("Failed", "The payment did not go through. You were not charged."));
	}));
	return true;
}

void UBharatVehicleDamageComponent::OnRep_Condition(const FBharatVehicleCondition& Previous)
{
	ApplyVisuals();
	OnConditionChanged.Broadcast(Condition);
	if (Previous.Breakdown != Condition.Breakdown)
	{
		OnBreakdown.Broadcast(Condition.Breakdown, Previous.Breakdown);
	}
}

void UBharatVehicleDamageComponent::ApplyVisuals() const
{
	USkeletalMeshComponent* Mesh = GetOwner() && GetNetMode() != NM_DedicatedServer ? GetOwner()->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
	if (!Mesh || !Mesh->GetSkeletalMeshAsset())
	{
		return;
	}
	for (int32 Index = 0; Index < Condition.Panels.Num() && Index < static_cast<int32>(EBharatVehiclePanel::MAX); ++Index)
	{
		Mesh->SetMorphTarget(FName(*FString::Printf(TEXT("Dent_%s"), PanelNames[Index])), 1.f - Condition.Panels[Index]);
		const FName Bone(*FString::Printf(TEXT("Part_%s"), PanelNames[Index]));
		if (Mesh->GetBoneIndex(Bone) != INDEX_NONE)
		{
			if (Condition.IsDetached(static_cast<EBharatVehiclePanel>(Index)))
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
