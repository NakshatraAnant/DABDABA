// Copyright Dabdaba project. All rights reserved.

#include "Character/DabdabaInjuryComponent.h"

#include "AbilitySystemComponent.h"
#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaServerBackendSubsystem.h"
#include "Character/DabdabaAbilitySystemComponent.h"
#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaCharacterData.h"
#include "Character/DabdabaCharacterTags.h"
#include "Character/DabdabaHealthAttributeSet.h"
#include "Character/DabdabaNeedsComponent.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Net/DabdabaGameMode.h"
#include "Net/DabdabaPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "Phone/DabdabaPhoneTypes.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "DabdabaInjury"

namespace
{
	namespace Inj = dabdaba::rules::injury;

	const FName SettingMaxHealth(TEXT("max_health"));
	const FName SettingReviveHealth(TEXT("revive_health"));
	const FName SettingHospitalHealth(TEXT("hospital_health"));
	const FName SettingHospitalBlood(TEXT("hospital_blood_volume"));
	const FName SettingAmbulanceEta(TEXT("ambulance_eta_seconds"));
	const FName SettingGiveUpAfter(TEXT("giveup_after_seconds"));
	const FName SettingFirstAidSeconds(TEXT("first_aid_seconds"));
	const FName SettingFirstAidReach(TEXT("first_aid_reach_cm"));
	const FName SettingFirstAidItem(TEXT("first_aid_item"));
	const FName SettingMemoryLossMinutes(TEXT("memory_loss_minutes"));
	const FName SettingPayFrom(TEXT("hospital_pay_from"));

	const FName RowFractureLeg(TEXT("fracture_leg"));
	const FName RowFractureArm(TEXT("fracture_arm"));
	const FName RowHeadInjury(TEXT("head_injury"));

	const FName PhoneAppHealth(TEXT("health"));

	constexpr int32 InjuryPartCount = 6;

	FString BodyPartId(EDabdabaBodyPart Part)
	{
		switch (Part)
		{
		case EDabdabaBodyPart::Head: return TEXT("head");
		case EDabdabaBodyPart::Torso: return TEXT("torso");
		case EDabdabaBodyPart::LeftArm: return TEXT("left_arm");
		case EDabdabaBodyPart::RightArm: return TEXT("right_arm");
		case EDabdabaBodyPart::LeftLeg: return TEXT("left_leg");
		case EDabdabaBodyPart::RightLeg: return TEXT("right_leg");
		}
		return TEXT("torso");
	}

	bool IsLegPart(EDabdabaBodyPart Part) { return Part == EDabdabaBodyPart::LeftLeg || Part == EDabdabaBodyPart::RightLeg; }
	bool IsArmPart(EDabdabaBodyPart Part) { return Part == EDabdabaBodyPart::LeftArm || Part == EDabdabaBodyPart::RightArm; }
}

UDabdabaInjuryComponent::UDabdabaInjuryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);

	BodyParts.SetNum(InjuryPartCount);
	for (int32 Index = 0; Index < InjuryPartCount; ++Index)
	{
		BodyParts[Index].Part = static_cast<EDabdabaBodyPart>(Index);
	}
}

void UDabdabaInjuryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Everyone sees wounds (limp, bandages, blood) and the downed state; timers matter to the owner and to medics.
	DOREPLIFETIME(UDabdabaInjuryComponent, BodyParts);
	DOREPLIFETIME(UDabdabaInjuryComponent, bDowned);
	DOREPLIFETIME(UDabdabaInjuryComponent, DownedEndsAtUnix);
	DOREPLIFETIME_CONDITION(UDabdabaInjuryComponent, GiveUpAllowedAtUnix, COND_OwnerOnly);
	DOREPLIFETIME(UDabdabaInjuryComponent, AmbulanceArrivesAtUnix);
	DOREPLIFETIME_CONDITION(UDabdabaInjuryComponent, MemoryLossUntilUnix, COND_OwnerOnly);
}

void UDabdabaInjuryComponent::BeginPlay()
{
	Super::BeginPlay();
	LoadTuning();
	if (HasAuthority())
	{
		const uint64 Seed = FPlatformTime::Cycles64() ^ (static_cast<uint64>(GetTypeHash(GetOwner()->GetName())) << 32);
		Random = Inj::FInjuryRandom(Seed);
		if (UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
		{
			const float MaxHealth = DabdabaCharacterData::GetInjurySetting(DabdabaCharacterData::GetContent(this), SettingMaxHealth, 100.f);
			AbilitySystem->SetNumericAttributeBase(UDabdabaHealthAttributeSet::GetMaxHealthAttribute(), MaxHealth);
			AbilitySystem->SetNumericAttributeBase(UDabdabaHealthAttributeSet::GetHealthAttribute(), MaxHealth);
		}
		BindAttributeWatch();
	}
}

void UDabdabaInjuryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	if (UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
	{
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UDabdabaHealthAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UDabdabaHealthAttributeSet::GetBloodVolumeAttribute()).Remove(BloodChangedHandle);
	}
	Super::EndPlay(EndPlayReason);
}

ADabdabaCharacter* UDabdabaInjuryComponent::GetDabdabaCharacter() const
{
	return Cast<ADabdabaCharacter>(GetOwner());
}

UDabdabaAbilitySystemComponent* UDabdabaInjuryComponent::GetAbilitySystem() const
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	return Character ? Character->GetDabdabaAbilitySystem() : nullptr;
}

int64 UDabdabaInjuryComponent::NowUnix() const
{
	const UWorld* World = GetWorld();
	const UDabdabaTimeSubsystem* Time = World ? World->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr;
	return Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
}

bool UDabdabaInjuryComponent::HasAuthority() const
{
	return GetOwner() && GetOwner()->HasAuthority();
}

bool UDabdabaInjuryComponent::AcceptsDamage() const
{
	return HasAuthority() && GetOwner()->CanBeDamaged();
}

void UDabdabaInjuryComponent::LoadTuning()
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	Tuning = DabdabaCharacterData::BuildInjuryTuning(Content);
	CrashBands = DabdabaCharacterData::BuildCrashBands(Content);
	TreatmentItems = DabdabaCharacterData::BuildTreatmentItems(Content);
}

void UDabdabaInjuryComponent::BindAttributeWatch()
{
	UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem)
	{
		UE_LOG(LogDabdabaCharacter, Error, TEXT("Injury component on %s has no ability system; collapse cannot be detected."), *GetNameSafe(GetOwner()));
		return;
	}
	HealthChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(UDabdabaHealthAttributeSet::GetHealthAttribute()).AddUObject(this, &UDabdabaInjuryComponent::HandleVitalChanged);
	BloodChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(UDabdabaHealthAttributeSet::GetBloodVolumeAttribute()).AddUObject(this, &UDabdabaInjuryComponent::HandleVitalChanged);
}

void UDabdabaInjuryComponent::HandleVitalChanged(const FOnAttributeChangeData& Data)
{
	if (bDowned || bPendingHospital || bApplyingTreatment)
	{
		return;
	}
	const UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem)
	{
		return;
	}
	const double Health = AbilitySystem->GetNumericAttribute(UDabdabaHealthAttributeSet::GetHealthAttribute());
	const double Blood = AbilitySystem->GetNumericAttribute(UDabdabaHealthAttributeSet::GetBloodVolumeAttribute());
	if (Inj::ShouldCollapse(Health, Blood, Tuning))
	{
		EnterDowned();
	}
}

void UDabdabaInjuryComponent::ApplyBodyDamage(const FDabdabaDamageEvent& Event)
{
	if (!AcceptsDamage())
	{
		return;
	}
	if (!FMath::IsFinite(Event.Damage) || Event.Damage < 0.f)
	{
		UE_LOG(LogDabdabaCharacter, Warning, TEXT("Rejected damage event with invalid amount %f on %s."), Event.Damage, *GetNameSafe(GetOwner()));
		return;
	}

	Inj::FHitInput Hit;
	Hit.Part = DabdabaCharacterData::ToRules(Event.BodyPart);
	Hit.Kind = DabdabaCharacterData::ToRules(Event.Kind);
	Hit.Damage = Event.Damage;
	Hit.BleedChance = FMath::Clamp(Event.BleedChance, 0.f, 1.f);
	Hit.FractureChance = FMath::Clamp(Event.FractureChance, 0.f, 1.f);
	Hit.bStoppedByArmour = Event.bStoppedByArmour;
	ApplyOutcome(Inj::ResolveHit(Hit, Tuning, Random));
	WakeOwner();
}

void UDabdabaInjuryComponent::ApplyCrashInjuries(float SpeedKmh, bool bEnclosedVehicle)
{
	if (!AcceptsDamage() || !FMath::IsFinite(SpeedKmh) || SpeedKmh <= 0.f)
	{
		return;
	}
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	Inj::FCrashInput Crash;
	Crash.SpeedKmh = SpeedKmh;
	Crash.Exposure = bEnclosedVehicle ? Inj::ECrashExposure::Enclosed : Inj::ECrashExposure::Open;
	Crash.bHelmet = Character && Character->IsWearingHelmet();
	Crash.bSeatbelt = Character && Character->IsWearingSeatbelt();
	for (const Inj::FHitOutcome& Outcome : Inj::ResolveCrash(Crash, CrashBands, Tuning, Random))
	{
		ApplyOutcome(Outcome);
	}
	WakeOwner();
}

void UDabdabaInjuryComponent::WakeOwner() const
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	if (UDabdabaNeedsComponent* Needs = Character ? Character->GetNeeds() : nullptr)
	{
		Needs->StopSleeping();
	}
}

void UDabdabaInjuryComponent::ApplyHealthLoss(float Amount)
{
	if (!AcceptsDamage() || !FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		return;
	}
	if (UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
	{
		AbilitySystem->ApplyDabdabaEffect(UDabdabaGE_Damage::StaticClass(), {{DabdabaTags::Data_Damage, Amount}}, FGameplayTagContainer());
	}
}

void UDabdabaInjuryComponent::ApplyOutcome(const Inj::FHitOutcome& Outcome)
{
	UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem)
	{
		return;
	}
	const int32 Index = static_cast<int32>(DabdabaCharacterData::FromRules(Outcome.Part));
	if (!BodyParts.IsValidIndex(Index))
	{
		return;
	}
	FDabdabaBodyPartState& PartState = BodyParts[Index];
	bool bChanged = false;

	const EDabdabaBleedSeverity NewBleed = DabdabaCharacterData::FromRules(Outcome.Bleed);
	if (NewBleed > PartState.Bleeding)
	{
		PartState.Bleeding = NewBleed;
		PartState.bBandaged = false;
		bChanged = true;
	}
	if (Outcome.bFracture && !PartState.bFractured)
	{
		PartState.bFractured = true;
		bChanged = true;
	}
	if (Outcome.bHeadInjury && !PartState.bHeadInjury)
	{
		PartState.bHeadInjury = true;
		bChanged = true;
	}

	if (bChanged)
	{
		RefreshBleedingEffect();
		RefreshConditionEffects();
		MarkChanged();
	}
	if (Outcome.HealthLoss > 0.0)
	{
		AbilitySystem->ApplyDabdabaEffect(UDabdabaGE_Damage::StaticClass(), {{DabdabaTags::Data_Damage, static_cast<float>(Outcome.HealthLoss)}}, FGameplayTagContainer());
	}
}

void UDabdabaInjuryComponent::RefreshBleedingEffect()
{
	UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem)
	{
		return;
	}
	int32 Minor = 0;
	int32 Severe = 0;
	for (const FDabdabaBodyPartState& Part : BodyParts)
	{
		Minor += Part.Bleeding == EDabdabaBleedSeverity::Minor ? 1 : 0;
		Severe += Part.Bleeding == EDabdabaBleedSeverity::Severe ? 1 : 0;
	}
	AbilitySystem->RemoveDabdabaEffect(BleedingHandle);
	if (Minor + Severe == 0)
	{
		return;
	}
	const Inj::FBleedTick Tick = Inj::TickBleeding(Minor, Severe, UDabdabaGE_Bleeding::PeriodSeconds, Tuning);
	const TMap<FGameplayTag, float> Magnitudes = {
		{DabdabaTags::Data_HealthPerPeriod, -static_cast<float>(Tick.HealthLoss)},
		{DabdabaTags::Data_BloodPerPeriod, -static_cast<float>(Tick.BloodLoss)},
	};
	BleedingHandle = AbilitySystem->ApplyDabdabaEffect(UDabdabaGE_Bleeding::StaticClass(), Magnitudes, FGameplayTagContainer(DabdabaTags::Injury_Bleeding));
}

void UDabdabaInjuryComponent::RefreshConditionEffects()
{
	UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem)
	{
		return;
	}
	const auto Sync = [AbilitySystem](bool bWanted, FActiveGameplayEffectHandle& Handle, TSubclassOf<UGameplayEffect> Effect, const FGameplayTag& Tag)
	{
		if (bWanted && !Handle.IsValid())
		{
			Handle = AbilitySystem->ApplyDabdabaEffect(Effect, {}, FGameplayTagContainer(Tag));
		}
		else if (!bWanted && Handle.IsValid())
		{
			AbilitySystem->RemoveDabdabaEffect(Handle);
		}
	};
	Sync(HasFracturedLeg(), LegFractureHandle, UDabdabaGE_Fracture::StaticClass(), DabdabaTags::Injury_Fracture_Leg);
	Sync(HasFracturedArm(), ArmFractureHandle, UDabdabaGE_Fracture::StaticClass(), DabdabaTags::Injury_Fracture_Arm);
	Sync(HasHeadInjury(), HeadInjuryHandle, UDabdabaGE_HeadInjury::StaticClass(), DabdabaTags::Injury_Head);
}

void UDabdabaInjuryComponent::StopAllBleeding()
{
	if (!HasAuthority())
	{
		return;
	}
	bool bChanged = false;
	for (FDabdabaBodyPartState& Part : BodyParts)
	{
		if (Part.Bleeding != EDabdabaBleedSeverity::None)
		{
			Part.Bleeding = EDabdabaBleedSeverity::None;
			Part.bBandaged = true;
			bChanged = true;
		}
	}
	if (bChanged)
	{
		RefreshBleedingEffect();
		MarkChanged();
	}
}

void UDabdabaInjuryComponent::EnterDowned()
{
	if (bDowned)
	{
		return;
	}
	UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const int32 WindowSeconds = FMath::Max(1, DabdabaCharacterData::GetEconomy(Content).DeathDownedWindowSeconds);
	const int32 GiveUpSeconds = FMath::Clamp(FMath::RoundToInt(DabdabaCharacterData::GetInjurySetting(Content, SettingGiveUpAfter, 60.f)), 0, WindowSeconds);

	bDowned = true;
	const int64 Now = NowUnix();
	DownedEndsAtUnix = Now + WindowSeconds;
	GiveUpAllowedAtUnix = Now + GiveUpSeconds;
	if (AbilitySystem)
	{
		DownedHandle = AbilitySystem->ApplyDabdabaEffect(UDabdabaGE_Downed::StaticClass(), {}, FGameplayTagContainer(DabdabaTags::State_Downed));
	}
	GetWorld()->GetTimerManager().SetTimer(DownedTimer, this, &UDabdabaInjuryComponent::HandleDownedExpired, static_cast<float>(WindowSeconds), false);

	UE_LOG(LogDabdabaCharacter, Log, TEXT("%s collapsed; downed window %d s."), *GetNameSafe(GetOwner()), WindowSeconds);
	NotifyOwner(LOCTEXT("DownedTitle", "You collapsed"),
		FText::Format(LOCTEXT("DownedBody", "Call an ambulance or wait for a medic. You will wake in hospital in {0} minutes."), FText::AsNumber(FMath::DivideAndRoundUp(WindowSeconds, 60))));
	OnDowned.Broadcast();
	if (ADabdabaCharacter* Character = GetDabdabaCharacter())
	{
		Character->HandleDownedChanged(true);
	}
}

void UDabdabaInjuryComponent::LeaveDowned()
{
	if (!bDowned)
	{
		return;
	}
	bDowned = false;
	DownedEndsAtUnix = 0;
	GiveUpAllowedAtUnix = 0;
	AmbulanceArrivesAtUnix = 0;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DownedTimer);
		World->GetTimerManager().ClearTimer(AmbulanceTimer);
	}
	if (UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
	{
		AbilitySystem->RemoveDabdabaEffect(DownedHandle);
	}
	OnRevived.Broadcast();
	if (ADabdabaCharacter* Character = GetDabdabaCharacter())
	{
		Character->HandleDownedChanged(false);
	}
}

void UDabdabaInjuryComponent::Revive(float Health)
{
	if (!HasAuthority() || !bDowned)
	{
		return;
	}
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const float ReviveHealth = Health > 0.f ? Health : DabdabaCharacterData::GetInjurySetting(Content, SettingReviveHealth, 25.f);
	UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (AbilitySystem)
	{
		// A revived character keeps at least enough blood not to collapse again at once.
		const float Blood = FMath::Max(AbilitySystem->GetNumericAttribute(UDabdabaHealthAttributeSet::GetBloodVolumeAttribute()), static_cast<float>(Tuning.CollapseBloodVolume) + 1.f);
		LeaveDowned();
		const TGuardValue<bool> Guard(bApplyingTreatment, true);
		AbilitySystem->ApplyDabdabaEffect(UDabdabaGE_Treatment::StaticClass(), {{DabdabaTags::Data_Health, ReviveHealth}, {DabdabaTags::Data_Blood, Blood}}, FGameplayTagContainer());
	}
	else
	{
		LeaveDowned();
	}
	MarkChanged();
}

void UDabdabaInjuryComponent::HandleDownedExpired()
{
	if (bDowned && !bPendingHospital)
	{
		UE_LOG(LogDabdabaCharacter, Log, TEXT("%s was not reached in time; waking in hospital."), *GetNameSafe(GetOwner()));
		SendToHospital(false, true);
	}
}

void UDabdabaInjuryComponent::ServerCallAmbulance_Implementation()
{
	if (!bDowned || bPendingHospital || AmbulanceArrivesAtUnix > 0)
	{
		return;
	}
	const float Eta = FMath::Max(1.f, DabdabaCharacterData::GetInjurySetting(DabdabaCharacterData::GetContent(this), SettingAmbulanceEta, 75.f));
	AmbulanceArrivesAtUnix = NowUnix() + FMath::CeilToInt64(Eta);
	GetWorld()->GetTimerManager().SetTimer(AmbulanceTimer, this, &UDabdabaInjuryComponent::HandleAmbulanceArrived, Eta, false);
	NotifyOwner(LOCTEXT("AmbulanceTitle", "Ambulance on the way"),
		FText::Format(LOCTEXT("AmbulanceBody", "Arriving in about {0} seconds."), FText::AsNumber(FMath::RoundToInt(Eta))));
	MarkChanged();
}

void UDabdabaInjuryComponent::HandleAmbulanceArrived()
{
	if (bDowned && !bPendingHospital)
	{
		// Reached in time: no memory loss, the call-out is on the bill.
		SendToHospital(true, false);
	}
	AmbulanceArrivesAtUnix = 0;
}

void UDabdabaInjuryComponent::ServerChooseHospital_Implementation()
{
	if (!bDowned || bPendingHospital || !CanChooseHospital())
	{
		return;
	}
	SendToHospital(false, true);
}

void UDabdabaInjuryComponent::SendToHospital(bool bByAmbulance, bool bMemoryLoss)
{
	if (!HasAuthority() || bPendingHospital)
	{
		return;
	}
	bPendingHospital = true;
	bPendingByAmbulance = bByAmbulance;
	bPendingMemoryLoss = bMemoryLoss;

	ADabdabaCharacter* Character = GetDabdabaCharacter();
	AController* Controller = Character ? Character->GetOwningController() : nullptr;
	ADabdabaGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ADabdabaGameMode>() : nullptr;
	if (GameMode && Controller)
	{
		GameMode->RespawnAtHospital(Controller);
	}
	else
	{
		// No controller (disconnected) or a test world: treat in place; the saved state carries the result.
		CompleteHospitalTreatment();
	}
}

void UDabdabaInjuryComponent::CompleteHospitalTreatment()
{
	if (!HasAuthority())
	{
		return;
	}
	const bool bByAmbulance = bPendingByAmbulance;
	const bool bMemoryLoss = bPendingMemoryLoss || (bDowned && !bPendingHospital);
	const Inj::FTreatmentNeeds Needs = BuildTreatmentNeeds(bByAmbulance);
	const std::vector<Inj::FBillLine> Bill = Inj::ComposeHospitalBill(Needs, TreatmentItems, Tuning);

	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const ADabdabaPlayerState* PlayerState = Character ? Character->GetDabdabaPlayerState() : nullptr;
	const FString CharacterId = PlayerState ? PlayerState->GetCharacterId() : FString();
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const FString PayFrom = DabdabaCharacterData::GetInjurySettingText(Content, SettingPayFrom, TEXT("bank"));
	if (!CharacterId.IsEmpty())
	{
		for (const Inj::FBillLine& Line : Bill)
		{
			ChargeBillLine(CharacterId, UTF8_TO_TCHAR(Line.ItemId.c_str()), Line.Quantity, PayFrom);
		}
	}

	// Treatment: every wound, fracture and head injury is dealt with; health and blood are restored.
	for (FDabdabaBodyPartState& Part : BodyParts)
	{
		Part.Bleeding = EDabdabaBleedSeverity::None;
		Part.bFractured = false;
		Part.bHeadInjury = false;
		Part.bBandaged = false;
	}
	RefreshBleedingEffect();
	RefreshConditionEffects();
	LeaveDowned();
	if (UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
	{
		const float Health = DabdabaCharacterData::GetInjurySetting(Content, SettingHospitalHealth, 100.f);
		const float Blood = DabdabaCharacterData::GetInjurySetting(Content, SettingHospitalBlood, 100.f);
		AbilitySystem->ApplyDabdabaEffect(UDabdabaGE_Treatment::StaticClass(), {{DabdabaTags::Data_Health, Health}, {DabdabaTags::Data_Blood, Blood}}, FGameplayTagContainer());
	}
	if (bMemoryLoss)
	{
		const float Minutes = DabdabaCharacterData::GetInjurySetting(Content, SettingMemoryLossMinutes, 15.f);
		MemoryLossUntilUnix = NowUnix() + FMath::RoundToInt64(Minutes * 60.f);
	}
	bPendingHospital = false;
	bPendingByAmbulance = false;
	bPendingMemoryLoss = false;

	NotifyOwner(LOCTEXT("DischargedTitle", "Discharged from hospital"),
		bMemoryLoss ? LOCTEXT("DischargedMemory", "You remember nothing of what happened before you collapsed. The hospital has charged your bank.")
					: LOCTEXT("DischargedBody", "You were treated. The hospital has charged your bank."));
	MarkChanged();
	OnHospitalDischarged.Broadcast(bMemoryLoss);
}

void UDabdabaInjuryComponent::ChargeBillLine(const FString& CharacterId, const FString& ItemId, int32 Quantity, const FString& PayFrom)
{
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UDabdabaServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;
	if (!Backend || Quantity <= 0 || ItemId.IsEmpty())
	{
		UE_LOG(LogDabdabaCharacter, Warning, TEXT("Hospital line %s x%d for %s not charged: no server backend."), *ItemId, Quantity, *CharacterId);
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	Payload->SetStringField(TEXT("item_id"), ItemId);
	Payload->SetNumberField(TEXT("quantity"), Quantity);
	Payload->SetStringField(TEXT("pay_from"), PayFrom);
	Payload->SetStringField(TEXT("reason"), TEXT("hospital"));
	Payload->SetStringField(TEXT("idempotency_key"), DabdabaNewIdempotencyKey());

	// Nakama takes what is missing from the other balance and waives what the patient cannot pay at all.
	Backend->CallServerRpc(TEXT("srv_charge"), Payload, FDabdabaRpcComplete::CreateLambda([CharacterId, ItemId, Quantity](const FDabdabaRpcResult& Result)
	{
		if (!Result.bOk)
		{
			UE_LOG(LogDabdabaCharacter, Warning, TEXT("Hospital charge %s x%d for %s failed: %s"), *ItemId, Quantity, *CharacterId, *Result.Reason);
		}
	}));
}

void UDabdabaInjuryComponent::ServerUseFirstAidKit_Implementation(AActor* Target)
{
	ADabdabaCharacter* Helper = GetDabdabaCharacter();
	AActor* Patient = Target ? Target : Helper;
	const ADabdabaCharacter* PatientCharacter = Cast<ADabdabaCharacter>(Patient);
	if (!Helper || !PatientCharacter || !PatientCharacter->GetInjuries() || bFirstAidInProgress || IsDowned())
	{
		return;
	}
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const float Reach = DabdabaCharacterData::GetInjurySetting(Content, SettingFirstAidReach, 250.f);
	if (FVector::DistSquared(Helper->GetActorLocation(), Patient->GetActorLocation()) > FMath::Square(Reach))
	{
		return;
	}
	if (!PatientCharacter->GetInjuries()->IsBleeding())
	{
		return;
	}
	bFirstAidInProgress = true;
	const float Seconds = FMath::Max(0.1f, DabdabaCharacterData::GetInjurySetting(Content, SettingFirstAidSeconds, 6.f));
	FTimerDelegate Finish = FTimerDelegate::CreateUObject(this, &UDabdabaInjuryComponent::FinishFirstAid, TWeakObjectPtr<AActor>(Patient));
	GetWorld()->GetTimerManager().SetTimer(FirstAidTimer, Finish, Seconds, false);
}

void UDabdabaInjuryComponent::FinishFirstAid(TWeakObjectPtr<AActor> Target)
{
	bFirstAidInProgress = false;
	ADabdabaCharacter* Helper = GetDabdabaCharacter();
	ADabdabaCharacter* Patient = Cast<ADabdabaCharacter>(Target.Get());
	if (!Helper || !Patient || !Patient->GetInjuries() || IsDowned())
	{
		return;
	}
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const float Reach = DabdabaCharacterData::GetInjurySetting(Content, SettingFirstAidReach, 250.f);
	if (FVector::DistSquared(Helper->GetActorLocation(), Patient->GetActorLocation()) > FMath::Square(Reach))
	{
		return;
	}
	const ADabdabaPlayerState* HelperState = Helper->GetDabdabaPlayerState();
	UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	UDabdabaServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;
	if (!HelperState || !Backend)
	{
		return;
	}
	// The kit is consumed from the helper's inventory by Nakama; bleeding stops only if it really existed.
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), HelperState->GetCharacterId());
	Payload->SetStringField(TEXT("item_id"), DabdabaCharacterData::GetInjurySettingText(Content, SettingFirstAidItem, TEXT("med_first_aid_kit")));
	Payload->SetNumberField(TEXT("quantity"), 1);
	TWeakObjectPtr<UDabdabaInjuryComponent> PatientInjuries(Patient->GetInjuries());
	Backend->CallServerRpc(TEXT("srv_item_consume"), Payload, FDabdabaRpcComplete::CreateLambda([PatientInjuries](const FDabdabaRpcResult& Result)
	{
		if (!Result.bOk)
		{
			UE_LOG(LogDabdabaCharacter, Log, TEXT("First-aid kit not used: %s"), *Result.Reason);
			return;
		}
		if (UDabdabaInjuryComponent* Injuries = PatientInjuries.Get())
		{
			Injuries->StopAllBleeding();
		}
	}));
}

FDabdabaBodyPartState UDabdabaInjuryComponent::GetBodyPart(EDabdabaBodyPart Part) const
{
	const int32 Index = static_cast<int32>(Part);
	return BodyParts.IsValidIndex(Index) ? BodyParts[Index] : FDabdabaBodyPartState();
}

bool UDabdabaInjuryComponent::IsBleeding() const
{
	return BodyParts.ContainsByPredicate([](const FDabdabaBodyPartState& Part) { return Part.Bleeding != EDabdabaBleedSeverity::None; });
}

bool UDabdabaInjuryComponent::HasFracturedLeg() const
{
	return BodyParts.ContainsByPredicate([](const FDabdabaBodyPartState& Part) { return Part.bFractured && IsLegPart(Part.Part); });
}

bool UDabdabaInjuryComponent::HasFracturedArm() const
{
	return BodyParts.ContainsByPredicate([](const FDabdabaBodyPartState& Part) { return Part.bFractured && IsArmPart(Part.Part); });
}

bool UDabdabaInjuryComponent::HasHeadInjury() const
{
	return BodyParts.ContainsByPredicate([](const FDabdabaBodyPartState& Part) { return Part.bHeadInjury; });
}

float UDabdabaInjuryComponent::GetSpeedMultiplier() const
{
	float Multiplier = 1.f;
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	if (HasFracturedLeg())
	{
		const FDabdabaInjuryRow* Row = DabdabaCharacterData::FindInjuryRow(Content, RowFractureLeg);
		Multiplier = FMath::Min(Multiplier, Row ? Row->SpeedMultiplier : 0.45f);
	}
	if (HasFracturedArm())
	{
		const FDabdabaInjuryRow* Row = DabdabaCharacterData::FindInjuryRow(Content, RowFractureArm);
		Multiplier = FMath::Min(Multiplier, Row ? Row->SpeedMultiplier : 1.f);
	}
	return FMath::Clamp(Multiplier, 0.f, 1.f);
}

bool UDabdabaInjuryComponent::BlocksSprint() const
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const FDabdabaInjuryRow* Leg = DabdabaCharacterData::FindInjuryRow(Content, RowFractureLeg);
	const FDabdabaInjuryRow* Arm = DabdabaCharacterData::FindInjuryRow(Content, RowFractureArm);
	return bDowned || (HasFracturedLeg() && (!Leg || Leg->bBlocksSprint)) || (HasFracturedArm() && Arm && Arm->bBlocksSprint);
}

bool UDabdabaInjuryComponent::BlocksTwoWheeler() const
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterData::GetContent(this);
	const FDabdabaInjuryRow* Leg = DabdabaCharacterData::FindInjuryRow(Content, RowFractureLeg);
	const FDabdabaInjuryRow* Arm = DabdabaCharacterData::FindInjuryRow(Content, RowFractureArm);
	return bDowned || (HasFracturedLeg() && (!Leg || Leg->bBlocksTwoWheeler)) || (HasFracturedArm() && Arm && Arm->bBlocksTwoWheeler);
}

bool UDabdabaInjuryComponent::BlocksAim() const
{
	const FDabdabaInjuryRow* Arm = DabdabaCharacterData::FindInjuryRow(DabdabaCharacterData::GetContent(this), RowFractureArm);
	return bDowned || (HasFracturedArm() && Arm && Arm->bBlocksAim);
}

float UDabdabaInjuryComponent::GetVisionBlur() const
{
	if (!HasHeadInjury())
	{
		return 0.f;
	}
	const FDabdabaInjuryRow* Row = DabdabaCharacterData::FindInjuryRow(DabdabaCharacterData::GetContent(this), RowHeadInjury);
	return FMath::Clamp(Row ? Row->VisionBlur : 0.5f, 0.f, 1.f);
}

int32 UDabdabaInjuryComponent::GetDownedSecondsLeft() const
{
	return bDowned ? static_cast<int32>(FMath::Max<int64>(0, DownedEndsAtUnix - NowUnix())) : 0;
}

bool UDabdabaInjuryComponent::CanChooseHospital() const
{
	return bDowned && NowUnix() >= GiveUpAllowedAtUnix;
}

int32 UDabdabaInjuryComponent::GetAmbulanceSecondsLeft() const
{
	return AmbulanceArrivesAtUnix > 0 ? static_cast<int32>(FMath::Max<int64>(0, AmbulanceArrivesAtUnix - NowUnix())) : 0;
}

bool UDabdabaInjuryComponent::IsMemoryLossActive() const
{
	return MemoryLossUntilUnix > 0 && NowUnix() < MemoryLossUntilUnix;
}

Inj::FTreatmentNeeds UDabdabaInjuryComponent::BuildTreatmentNeeds(bool bAmbulance) const
{
	Inj::FTreatmentNeeds Needs;
	Needs.bCollapsed = bDowned || bPendingHospital;
	Needs.bAmbulance = bAmbulance;
	for (const FDabdabaBodyPartState& Part : BodyParts)
	{
		// A bandaged wound still needs cleaning and stitching at the hospital.
		Needs.OpenWounds += (Part.Bleeding != EDabdabaBleedSeverity::None || Part.bBandaged) ? 1 : 0;
		Needs.Fractures += Part.bFractured ? 1 : 0;
		Needs.bHeadInjury = Needs.bHeadInjury || Part.bHeadInjury;
		const bool bCore = Part.Part == EDabdabaBodyPart::Torso || Part.Part == EDabdabaBodyPart::Head;
		Needs.bSevereTorsoOrHeadBleed = Needs.bSevereTorsoOrHeadBleed || (bCore && Part.Bleeding == EDabdabaBleedSeverity::Severe);
	}
	const UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	Needs.BloodVolume = AbilitySystem ? AbilitySystem->GetNumericAttribute(UDabdabaHealthAttributeSet::GetBloodVolumeAttribute()) : 100.0;
	return Needs;
}

TSharedRef<FJsonObject> UDabdabaInjuryComponent::SaveState() const
{
	const TSharedRef<FJsonObject> State = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Parts;
	for (const FDabdabaBodyPartState& Part : BodyParts)
	{
		if (!Part.IsHurt() && !Part.bBandaged)
		{
			continue;
		}
		const TSharedRef<FJsonObject> Entry = MakeShared<FJsonObject>();
		Entry->SetStringField(TEXT("part"), BodyPartId(Part.Part));
		Entry->SetNumberField(TEXT("bleeding"), static_cast<int32>(Part.Bleeding));
		Entry->SetBoolField(TEXT("fractured"), Part.bFractured);
		Entry->SetBoolField(TEXT("head_injury"), Part.bHeadInjury);
		Entry->SetBoolField(TEXT("bandaged"), Part.bBandaged);
		Parts.Add(MakeShared<FJsonValueObject>(Entry));
	}
	State->SetArrayField(TEXT("parts"), Parts);
	const UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (AbilitySystem)
	{
		State->SetNumberField(TEXT("health"), AbilitySystem->GetNumericAttribute(UDabdabaHealthAttributeSet::GetHealthAttribute()));
		State->SetNumberField(TEXT("blood"), AbilitySystem->GetNumericAttribute(UDabdabaHealthAttributeSet::GetBloodVolumeAttribute()));
	}
	State->SetBoolField(TEXT("collapsed"), NeedsHospitalOnJoin());
	State->SetNumberField(TEXT("memory_loss_until"), static_cast<double>(MemoryLossUntilUnix));
	return State;
}

void UDabdabaInjuryComponent::LoadState(const FJsonObject& State)
{
	if (!HasAuthority())
	{
		return;
	}
	for (FDabdabaBodyPartState& Part : BodyParts)
	{
		const EDabdabaBodyPart Id = Part.Part;
		Part = FDabdabaBodyPartState();
		Part.Part = Id;
	}
	const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
	if (State.TryGetArrayField(TEXT("parts"), Parts))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Parts)
		{
			const TSharedPtr<FJsonObject> Entry = Value.IsValid() ? Value->AsObject() : nullptr;
			if (!Entry)
			{
				continue;
			}
			const FString PartId = DabdabaBackendJson::GetString(*Entry, TEXT("part"));
			for (FDabdabaBodyPartState& Part : BodyParts)
			{
				if (BodyPartId(Part.Part) != PartId)
				{
					continue;
				}
				Part.Bleeding = static_cast<EDabdabaBleedSeverity>(FMath::Clamp<int64>(DabdabaBackendJson::GetInt64(*Entry, TEXT("bleeding")), 0, 2));
				Part.bFractured = DabdabaBackendJson::GetBool(*Entry, TEXT("fractured"));
				Part.bHeadInjury = DabdabaBackendJson::GetBool(*Entry, TEXT("head_injury"));
				Part.bBandaged = DabdabaBackendJson::GetBool(*Entry, TEXT("bandaged"));
			}
		}
	}
	if (UDabdabaAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
	{
		const float MaxHealth = AbilitySystem->GetNumericAttribute(UDabdabaHealthAttributeSet::GetMaxHealthAttribute());
		const float Health = FMath::Clamp(static_cast<float>(DabdabaBackendJson::GetNumber(State, TEXT("health"), MaxHealth)), 1.f, MaxHealth);
		const float Blood = FMath::Clamp(static_cast<float>(DabdabaBackendJson::GetNumber(State, TEXT("blood"), 100.0)), 0.f, 100.f);
		const TGuardValue<bool> Guard(bApplyingTreatment, true);
		AbilitySystem->ApplyDabdabaEffect(UDabdabaGE_Treatment::StaticClass(), {{DabdabaTags::Data_Health, Health}, {DabdabaTags::Data_Blood, Blood}}, FGameplayTagContainer());
	}
	MemoryLossUntilUnix = DabdabaBackendJson::GetInt64(State, TEXT("memory_loss_until"));
	// A character saved while down wakes in hospital: the game mode spawns them there and calls CompleteHospitalTreatment.
	if (DabdabaBackendJson::GetBool(State, TEXT("collapsed")))
	{
		bPendingHospital = true;
		bPendingByAmbulance = false;
		bPendingMemoryLoss = true;
	}
	RefreshBleedingEffect();
	RefreshConditionEffects();
	MarkChanged();
}

void UDabdabaInjuryComponent::NotifyOwner(const FText& Title, const FText& Body) const
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	APlayerController* Controller = Character ? Cast<APlayerController>(Character->GetOwningController()) : nullptr;
	if (!Controller)
	{
		return;
	}
	FDabdabaPhoneNotification Notification;
	Notification.App = PhoneAppHealth;
	Notification.Title = Title;
	Notification.Body = Body;
	UDabdabaPhoneComponent::PushNotification(Controller, Notification);
}

void UDabdabaInjuryComponent::MarkChanged()
{
	OnInjuriesChanged.Broadcast();
}

void UDabdabaInjuryComponent::OnRep_BodyParts()
{
	OnInjuriesChanged.Broadcast();
}

void UDabdabaInjuryComponent::OnRep_Downed()
{
	if (bDowned)
	{
		OnDowned.Broadcast();
	}
	else
	{
		OnRevived.Broadcast();
	}
	if (ADabdabaCharacter* Character = GetDabdabaCharacter())
	{
		Character->HandleDownedChanged(bDowned);
	}
}

#undef LOCTEXT_NAMESPACE
