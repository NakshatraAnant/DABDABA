// Copyright Bharat project. All rights reserved.

#include "Character/BharatInjuryComponent.h"

#include "AbilitySystemComponent.h"
#include "Backend/BharatBackendJson.h"
#include "Backend/BharatServerBackendSubsystem.h"
#include "Character/BharatAbilitySystemComponent.h"
#include "Character/BharatCharacter.h"
#include "Character/BharatCharacterData.h"
#include "Character/BharatCharacterTags.h"
#include "Character/BharatHealthAttributeSet.h"
#include "Character/BharatNeedsComponent.h"
#include "Core/BharatTimeSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Net/BharatGameMode.h"
#include "Net/BharatPlayerState.h"
#include "Net/UnrealNetwork.h"
#include "Phone/BharatPhoneComponent.h"
#include "Phone/BharatPhoneTypes.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "BharatInjury"

namespace
{
	namespace Inj = bharat::rules::injury;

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

	FString BodyPartId(EBharatBodyPart Part)
	{
		switch (Part)
		{
		case EBharatBodyPart::Head: return TEXT("head");
		case EBharatBodyPart::Torso: return TEXT("torso");
		case EBharatBodyPart::LeftArm: return TEXT("left_arm");
		case EBharatBodyPart::RightArm: return TEXT("right_arm");
		case EBharatBodyPart::LeftLeg: return TEXT("left_leg");
		case EBharatBodyPart::RightLeg: return TEXT("right_leg");
		}
		return TEXT("torso");
	}

	bool IsLegPart(EBharatBodyPart Part) { return Part == EBharatBodyPart::LeftLeg || Part == EBharatBodyPart::RightLeg; }
	bool IsArmPart(EBharatBodyPart Part) { return Part == EBharatBodyPart::LeftArm || Part == EBharatBodyPart::RightArm; }
}

UBharatInjuryComponent::UBharatInjuryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);

	BodyParts.SetNum(InjuryPartCount);
	for (int32 Index = 0; Index < InjuryPartCount; ++Index)
	{
		BodyParts[Index].Part = static_cast<EBharatBodyPart>(Index);
	}
}

void UBharatInjuryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Everyone sees wounds (limp, bandages, blood) and the downed state; timers matter to the owner and to medics.
	DOREPLIFETIME(UBharatInjuryComponent, BodyParts);
	DOREPLIFETIME(UBharatInjuryComponent, bDowned);
	DOREPLIFETIME(UBharatInjuryComponent, DownedEndsAtUnix);
	DOREPLIFETIME_CONDITION(UBharatInjuryComponent, GiveUpAllowedAtUnix, COND_OwnerOnly);
	DOREPLIFETIME(UBharatInjuryComponent, AmbulanceArrivesAtUnix);
	DOREPLIFETIME_CONDITION(UBharatInjuryComponent, MemoryLossUntilUnix, COND_OwnerOnly);
}

void UBharatInjuryComponent::BeginPlay()
{
	Super::BeginPlay();
	LoadTuning();
	if (HasAuthority())
	{
		const uint64 Seed = FPlatformTime::Cycles64() ^ (static_cast<uint64>(GetTypeHash(GetOwner()->GetName())) << 32);
		Random = Inj::FInjuryRandom(Seed);
		if (UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
		{
			const float MaxHealth = BharatCharacterData::GetInjurySetting(BharatCharacterData::GetContent(this), SettingMaxHealth, 100.f);
			AbilitySystem->SetNumericAttributeBase(UBharatHealthAttributeSet::GetMaxHealthAttribute(), MaxHealth);
			AbilitySystem->SetNumericAttributeBase(UBharatHealthAttributeSet::GetHealthAttribute(), MaxHealth);
		}
		BindAttributeWatch();
	}
}

void UBharatInjuryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearAllTimersForObject(this);
	}
	if (UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
	{
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UBharatHealthAttributeSet::GetHealthAttribute()).Remove(HealthChangedHandle);
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UBharatHealthAttributeSet::GetBloodVolumeAttribute()).Remove(BloodChangedHandle);
	}
	Super::EndPlay(EndPlayReason);
}

ABharatCharacter* UBharatInjuryComponent::GetBharatCharacter() const
{
	return Cast<ABharatCharacter>(GetOwner());
}

UBharatAbilitySystemComponent* UBharatInjuryComponent::GetAbilitySystem() const
{
	const ABharatCharacter* Character = GetBharatCharacter();
	return Character ? Character->GetBharatAbilitySystem() : nullptr;
}

int64 UBharatInjuryComponent::NowUnix() const
{
	const UWorld* World = GetWorld();
	const UBharatTimeSubsystem* Time = World ? World->GetSubsystem<UBharatTimeSubsystem>() : nullptr;
	return Time ? Time->GetServerUnixSeconds() : FDateTime::UtcNow().ToUnixTimestamp();
}

bool UBharatInjuryComponent::HasAuthority() const
{
	return GetOwner() && GetOwner()->HasAuthority();
}

bool UBharatInjuryComponent::AcceptsDamage() const
{
	return HasAuthority() && GetOwner()->CanBeDamaged();
}

void UBharatInjuryComponent::LoadTuning()
{
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	Tuning = BharatCharacterData::BuildInjuryTuning(Content);
	CrashBands = BharatCharacterData::BuildCrashBands(Content);
	TreatmentItems = BharatCharacterData::BuildTreatmentItems(Content);
}

void UBharatInjuryComponent::BindAttributeWatch()
{
	UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem)
	{
		UE_LOG(LogBharatCharacter, Error, TEXT("Injury component on %s has no ability system; collapse cannot be detected."), *GetNameSafe(GetOwner()));
		return;
	}
	HealthChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(UBharatHealthAttributeSet::GetHealthAttribute()).AddUObject(this, &UBharatInjuryComponent::HandleVitalChanged);
	BloodChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(UBharatHealthAttributeSet::GetBloodVolumeAttribute()).AddUObject(this, &UBharatInjuryComponent::HandleVitalChanged);
}

void UBharatInjuryComponent::HandleVitalChanged(const FOnAttributeChangeData& Data)
{
	if (bDowned || bPendingHospital || bApplyingTreatment)
	{
		return;
	}
	const UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem)
	{
		return;
	}
	const double Health = AbilitySystem->GetNumericAttribute(UBharatHealthAttributeSet::GetHealthAttribute());
	const double Blood = AbilitySystem->GetNumericAttribute(UBharatHealthAttributeSet::GetBloodVolumeAttribute());
	if (Inj::ShouldCollapse(Health, Blood, Tuning))
	{
		EnterDowned();
	}
}

void UBharatInjuryComponent::ApplyBodyDamage(const FBharatDamageEvent& Event)
{
	if (!AcceptsDamage())
	{
		return;
	}
	if (!FMath::IsFinite(Event.Damage) || Event.Damage < 0.f)
	{
		UE_LOG(LogBharatCharacter, Warning, TEXT("Rejected damage event with invalid amount %f on %s."), Event.Damage, *GetNameSafe(GetOwner()));
		return;
	}

	Inj::FHitInput Hit;
	Hit.Part = BharatCharacterData::ToRules(Event.BodyPart);
	Hit.Kind = BharatCharacterData::ToRules(Event.Kind);
	Hit.Damage = Event.Damage;
	Hit.BleedChance = FMath::Clamp(Event.BleedChance, 0.f, 1.f);
	Hit.FractureChance = FMath::Clamp(Event.FractureChance, 0.f, 1.f);
	Hit.bStoppedByArmour = Event.bStoppedByArmour;
	ApplyOutcome(Inj::ResolveHit(Hit, Tuning, Random));
	WakeOwner();
}

void UBharatInjuryComponent::ApplyCrashInjuries(float SpeedKmh, bool bEnclosedVehicle)
{
	if (!AcceptsDamage() || !FMath::IsFinite(SpeedKmh) || SpeedKmh <= 0.f)
	{
		return;
	}
	const ABharatCharacter* Character = GetBharatCharacter();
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

void UBharatInjuryComponent::WakeOwner() const
{
	const ABharatCharacter* Character = GetBharatCharacter();
	if (UBharatNeedsComponent* Needs = Character ? Character->GetNeeds() : nullptr)
	{
		Needs->StopSleeping();
	}
}

void UBharatInjuryComponent::ApplyHealthLoss(float Amount)
{
	if (!AcceptsDamage() || !FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		return;
	}
	if (UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
	{
		AbilitySystem->ApplyBharatEffect(UBharatGE_Damage::StaticClass(), {{BharatTags::Data_Damage, Amount}}, FGameplayTagContainer());
	}
}

void UBharatInjuryComponent::ApplyOutcome(const Inj::FHitOutcome& Outcome)
{
	UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem)
	{
		return;
	}
	const int32 Index = static_cast<int32>(BharatCharacterData::FromRules(Outcome.Part));
	if (!BodyParts.IsValidIndex(Index))
	{
		return;
	}
	FBharatBodyPartState& PartState = BodyParts[Index];
	bool bChanged = false;

	const EBharatBleedSeverity NewBleed = BharatCharacterData::FromRules(Outcome.Bleed);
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
		AbilitySystem->ApplyBharatEffect(UBharatGE_Damage::StaticClass(), {{BharatTags::Data_Damage, static_cast<float>(Outcome.HealthLoss)}}, FGameplayTagContainer());
	}
}

void UBharatInjuryComponent::RefreshBleedingEffect()
{
	UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem)
	{
		return;
	}
	int32 Minor = 0;
	int32 Severe = 0;
	for (const FBharatBodyPartState& Part : BodyParts)
	{
		Minor += Part.Bleeding == EBharatBleedSeverity::Minor ? 1 : 0;
		Severe += Part.Bleeding == EBharatBleedSeverity::Severe ? 1 : 0;
	}
	AbilitySystem->RemoveBharatEffect(BleedingHandle);
	if (Minor + Severe == 0)
	{
		return;
	}
	const Inj::FBleedTick Tick = Inj::TickBleeding(Minor, Severe, UBharatGE_Bleeding::PeriodSeconds, Tuning);
	const TMap<FGameplayTag, float> Magnitudes = {
		{BharatTags::Data_HealthPerPeriod, -static_cast<float>(Tick.HealthLoss)},
		{BharatTags::Data_BloodPerPeriod, -static_cast<float>(Tick.BloodLoss)},
	};
	BleedingHandle = AbilitySystem->ApplyBharatEffect(UBharatGE_Bleeding::StaticClass(), Magnitudes, FGameplayTagContainer(BharatTags::Injury_Bleeding));
}

void UBharatInjuryComponent::RefreshConditionEffects()
{
	UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (!AbilitySystem)
	{
		return;
	}
	const auto Sync = [AbilitySystem](bool bWanted, FActiveGameplayEffectHandle& Handle, TSubclassOf<UGameplayEffect> Effect, const FGameplayTag& Tag)
	{
		if (bWanted && !Handle.IsValid())
		{
			Handle = AbilitySystem->ApplyBharatEffect(Effect, {}, FGameplayTagContainer(Tag));
		}
		else if (!bWanted && Handle.IsValid())
		{
			AbilitySystem->RemoveBharatEffect(Handle);
		}
	};
	Sync(HasFracturedLeg(), LegFractureHandle, UBharatGE_Fracture::StaticClass(), BharatTags::Injury_Fracture_Leg);
	Sync(HasFracturedArm(), ArmFractureHandle, UBharatGE_Fracture::StaticClass(), BharatTags::Injury_Fracture_Arm);
	Sync(HasHeadInjury(), HeadInjuryHandle, UBharatGE_HeadInjury::StaticClass(), BharatTags::Injury_Head);
}

void UBharatInjuryComponent::StopAllBleeding()
{
	if (!HasAuthority())
	{
		return;
	}
	bool bChanged = false;
	for (FBharatBodyPartState& Part : BodyParts)
	{
		if (Part.Bleeding != EBharatBleedSeverity::None)
		{
			Part.Bleeding = EBharatBleedSeverity::None;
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

void UBharatInjuryComponent::EnterDowned()
{
	if (bDowned)
	{
		return;
	}
	UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const int32 WindowSeconds = FMath::Max(1, BharatCharacterData::GetEconomy(Content).DeathDownedWindowSeconds);
	const int32 GiveUpSeconds = FMath::Clamp(FMath::RoundToInt(BharatCharacterData::GetInjurySetting(Content, SettingGiveUpAfter, 60.f)), 0, WindowSeconds);

	bDowned = true;
	const int64 Now = NowUnix();
	DownedEndsAtUnix = Now + WindowSeconds;
	GiveUpAllowedAtUnix = Now + GiveUpSeconds;
	if (AbilitySystem)
	{
		DownedHandle = AbilitySystem->ApplyBharatEffect(UBharatGE_Downed::StaticClass(), {}, FGameplayTagContainer(BharatTags::State_Downed));
	}
	GetWorld()->GetTimerManager().SetTimer(DownedTimer, this, &UBharatInjuryComponent::HandleDownedExpired, static_cast<float>(WindowSeconds), false);

	UE_LOG(LogBharatCharacter, Log, TEXT("%s collapsed; downed window %d s."), *GetNameSafe(GetOwner()), WindowSeconds);
	NotifyOwner(LOCTEXT("DownedTitle", "You collapsed"),
		FText::Format(LOCTEXT("DownedBody", "Call an ambulance or wait for a medic. You will wake in hospital in {0} minutes."), FText::AsNumber(FMath::DivideAndRoundUp(WindowSeconds, 60))));
	OnDowned.Broadcast();
	if (ABharatCharacter* Character = GetBharatCharacter())
	{
		Character->HandleDownedChanged(true);
	}
}

void UBharatInjuryComponent::LeaveDowned()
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
	if (UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
	{
		AbilitySystem->RemoveBharatEffect(DownedHandle);
	}
	OnRevived.Broadcast();
	if (ABharatCharacter* Character = GetBharatCharacter())
	{
		Character->HandleDownedChanged(false);
	}
}

void UBharatInjuryComponent::Revive(float Health)
{
	if (!HasAuthority() || !bDowned)
	{
		return;
	}
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const float ReviveHealth = Health > 0.f ? Health : BharatCharacterData::GetInjurySetting(Content, SettingReviveHealth, 25.f);
	UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (AbilitySystem)
	{
		// A revived character keeps at least enough blood not to collapse again at once.
		const float Blood = FMath::Max(AbilitySystem->GetNumericAttribute(UBharatHealthAttributeSet::GetBloodVolumeAttribute()), static_cast<float>(Tuning.CollapseBloodVolume) + 1.f);
		LeaveDowned();
		const TGuardValue<bool> Guard(bApplyingTreatment, true);
		AbilitySystem->ApplyBharatEffect(UBharatGE_Treatment::StaticClass(), {{BharatTags::Data_Health, ReviveHealth}, {BharatTags::Data_Blood, Blood}}, FGameplayTagContainer());
	}
	else
	{
		LeaveDowned();
	}
	MarkChanged();
}

void UBharatInjuryComponent::HandleDownedExpired()
{
	if (bDowned && !bPendingHospital)
	{
		UE_LOG(LogBharatCharacter, Log, TEXT("%s was not reached in time; waking in hospital."), *GetNameSafe(GetOwner()));
		SendToHospital(false, true);
	}
}

void UBharatInjuryComponent::ServerCallAmbulance_Implementation()
{
	if (!bDowned || bPendingHospital || AmbulanceArrivesAtUnix > 0)
	{
		return;
	}
	const float Eta = FMath::Max(1.f, BharatCharacterData::GetInjurySetting(BharatCharacterData::GetContent(this), SettingAmbulanceEta, 75.f));
	AmbulanceArrivesAtUnix = NowUnix() + FMath::CeilToInt64(Eta);
	GetWorld()->GetTimerManager().SetTimer(AmbulanceTimer, this, &UBharatInjuryComponent::HandleAmbulanceArrived, Eta, false);
	NotifyOwner(LOCTEXT("AmbulanceTitle", "Ambulance on the way"),
		FText::Format(LOCTEXT("AmbulanceBody", "Arriving in about {0} seconds."), FText::AsNumber(FMath::RoundToInt(Eta))));
	MarkChanged();
}

void UBharatInjuryComponent::HandleAmbulanceArrived()
{
	if (bDowned && !bPendingHospital)
	{
		// Reached in time: no memory loss, the call-out is on the bill.
		SendToHospital(true, false);
	}
	AmbulanceArrivesAtUnix = 0;
}

void UBharatInjuryComponent::ServerChooseHospital_Implementation()
{
	if (!bDowned || bPendingHospital || !CanChooseHospital())
	{
		return;
	}
	SendToHospital(false, true);
}

void UBharatInjuryComponent::SendToHospital(bool bByAmbulance, bool bMemoryLoss)
{
	if (!HasAuthority() || bPendingHospital)
	{
		return;
	}
	bPendingHospital = true;
	bPendingByAmbulance = bByAmbulance;
	bPendingMemoryLoss = bMemoryLoss;

	ABharatCharacter* Character = GetBharatCharacter();
	AController* Controller = Character ? Character->GetOwningController() : nullptr;
	ABharatGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ABharatGameMode>() : nullptr;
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

void UBharatInjuryComponent::CompleteHospitalTreatment()
{
	if (!HasAuthority())
	{
		return;
	}
	const bool bByAmbulance = bPendingByAmbulance;
	const bool bMemoryLoss = bPendingMemoryLoss || (bDowned && !bPendingHospital);
	const Inj::FTreatmentNeeds Needs = BuildTreatmentNeeds(bByAmbulance);
	const std::vector<Inj::FBillLine> Bill = Inj::ComposeHospitalBill(Needs, TreatmentItems, Tuning);

	const ABharatCharacter* Character = GetBharatCharacter();
	const ABharatPlayerState* PlayerState = Character ? Character->GetBharatPlayerState() : nullptr;
	const FString CharacterId = PlayerState ? PlayerState->GetCharacterId() : FString();
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const FString PayFrom = BharatCharacterData::GetInjurySettingText(Content, SettingPayFrom, TEXT("bank"));
	if (!CharacterId.IsEmpty())
	{
		for (const Inj::FBillLine& Line : Bill)
		{
			ChargeBillLine(CharacterId, UTF8_TO_TCHAR(Line.ItemId.c_str()), Line.Quantity, PayFrom);
		}
	}

	// Treatment: every wound, fracture and head injury is dealt with; health and blood are restored.
	for (FBharatBodyPartState& Part : BodyParts)
	{
		Part.Bleeding = EBharatBleedSeverity::None;
		Part.bFractured = false;
		Part.bHeadInjury = false;
		Part.bBandaged = false;
	}
	RefreshBleedingEffect();
	RefreshConditionEffects();
	LeaveDowned();
	if (UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
	{
		const float Health = BharatCharacterData::GetInjurySetting(Content, SettingHospitalHealth, 100.f);
		const float Blood = BharatCharacterData::GetInjurySetting(Content, SettingHospitalBlood, 100.f);
		AbilitySystem->ApplyBharatEffect(UBharatGE_Treatment::StaticClass(), {{BharatTags::Data_Health, Health}, {BharatTags::Data_Blood, Blood}}, FGameplayTagContainer());
	}
	if (bMemoryLoss)
	{
		const float Minutes = BharatCharacterData::GetInjurySetting(Content, SettingMemoryLossMinutes, 15.f);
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

void UBharatInjuryComponent::ChargeBillLine(const FString& CharacterId, const FString& ItemId, int32 Quantity, const FString& PayFrom)
{
	UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UBharatServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;
	if (!Backend || Quantity <= 0 || ItemId.IsEmpty())
	{
		UE_LOG(LogBharatCharacter, Warning, TEXT("Hospital line %s x%d for %s not charged: no server backend."), *ItemId, Quantity, *CharacterId);
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	Payload->SetStringField(TEXT("item_id"), ItemId);
	Payload->SetNumberField(TEXT("quantity"), Quantity);
	Payload->SetStringField(TEXT("pay_from"), PayFrom);
	Payload->SetStringField(TEXT("reason"), TEXT("hospital"));
	Payload->SetStringField(TEXT("idempotency_key"), BharatNewIdempotencyKey());

	// Nakama takes what is missing from the other balance and waives what the patient cannot pay at all.
	Backend->CallServerRpc(TEXT("srv_charge"), Payload, FBharatRpcComplete::CreateLambda([CharacterId, ItemId, Quantity](const FBharatRpcResult& Result)
	{
		if (!Result.bOk)
		{
			UE_LOG(LogBharatCharacter, Warning, TEXT("Hospital charge %s x%d for %s failed: %s"), *ItemId, Quantity, *CharacterId, *Result.Reason);
		}
	}));
}

void UBharatInjuryComponent::ServerUseFirstAidKit_Implementation(AActor* Target)
{
	ABharatCharacter* Helper = GetBharatCharacter();
	AActor* Patient = Target ? Target : Helper;
	const ABharatCharacter* PatientCharacter = Cast<ABharatCharacter>(Patient);
	if (!Helper || !PatientCharacter || !PatientCharacter->GetInjuries() || bFirstAidInProgress || IsDowned())
	{
		return;
	}
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const float Reach = BharatCharacterData::GetInjurySetting(Content, SettingFirstAidReach, 250.f);
	if (FVector::DistSquared(Helper->GetActorLocation(), Patient->GetActorLocation()) > FMath::Square(Reach))
	{
		return;
	}
	if (!PatientCharacter->GetInjuries()->IsBleeding())
	{
		return;
	}
	bFirstAidInProgress = true;
	const float Seconds = FMath::Max(0.1f, BharatCharacterData::GetInjurySetting(Content, SettingFirstAidSeconds, 6.f));
	FTimerDelegate Finish = FTimerDelegate::CreateUObject(this, &UBharatInjuryComponent::FinishFirstAid, TWeakObjectPtr<AActor>(Patient));
	GetWorld()->GetTimerManager().SetTimer(FirstAidTimer, Finish, Seconds, false);
}

void UBharatInjuryComponent::FinishFirstAid(TWeakObjectPtr<AActor> Target)
{
	bFirstAidInProgress = false;
	ABharatCharacter* Helper = GetBharatCharacter();
	ABharatCharacter* Patient = Cast<ABharatCharacter>(Target.Get());
	if (!Helper || !Patient || !Patient->GetInjuries() || IsDowned())
	{
		return;
	}
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const float Reach = BharatCharacterData::GetInjurySetting(Content, SettingFirstAidReach, 250.f);
	if (FVector::DistSquared(Helper->GetActorLocation(), Patient->GetActorLocation()) > FMath::Square(Reach))
	{
		return;
	}
	const ABharatPlayerState* HelperState = Helper->GetBharatPlayerState();
	UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	UBharatServerBackendSubsystem* Backend = GameInstance ? GameInstance->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;
	if (!HelperState || !Backend)
	{
		return;
	}
	// The kit is consumed from the helper's inventory by Nakama; bleeding stops only if it really existed.
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), HelperState->GetCharacterId());
	Payload->SetStringField(TEXT("item_id"), BharatCharacterData::GetInjurySettingText(Content, SettingFirstAidItem, TEXT("med_first_aid_kit")));
	Payload->SetNumberField(TEXT("quantity"), 1);
	TWeakObjectPtr<UBharatInjuryComponent> PatientInjuries(Patient->GetInjuries());
	Backend->CallServerRpc(TEXT("srv_item_consume"), Payload, FBharatRpcComplete::CreateLambda([PatientInjuries](const FBharatRpcResult& Result)
	{
		if (!Result.bOk)
		{
			UE_LOG(LogBharatCharacter, Log, TEXT("First-aid kit not used: %s"), *Result.Reason);
			return;
		}
		if (UBharatInjuryComponent* Injuries = PatientInjuries.Get())
		{
			Injuries->StopAllBleeding();
		}
	}));
}

FBharatBodyPartState UBharatInjuryComponent::GetBodyPart(EBharatBodyPart Part) const
{
	const int32 Index = static_cast<int32>(Part);
	return BodyParts.IsValidIndex(Index) ? BodyParts[Index] : FBharatBodyPartState();
}

bool UBharatInjuryComponent::IsBleeding() const
{
	return BodyParts.ContainsByPredicate([](const FBharatBodyPartState& Part) { return Part.Bleeding != EBharatBleedSeverity::None; });
}

bool UBharatInjuryComponent::HasFracturedLeg() const
{
	return BodyParts.ContainsByPredicate([](const FBharatBodyPartState& Part) { return Part.bFractured && IsLegPart(Part.Part); });
}

bool UBharatInjuryComponent::HasFracturedArm() const
{
	return BodyParts.ContainsByPredicate([](const FBharatBodyPartState& Part) { return Part.bFractured && IsArmPart(Part.Part); });
}

bool UBharatInjuryComponent::HasHeadInjury() const
{
	return BodyParts.ContainsByPredicate([](const FBharatBodyPartState& Part) { return Part.bHeadInjury; });
}

float UBharatInjuryComponent::GetSpeedMultiplier() const
{
	float Multiplier = 1.f;
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	if (HasFracturedLeg())
	{
		const FBharatInjuryRow* Row = BharatCharacterData::FindInjuryRow(Content, RowFractureLeg);
		Multiplier = FMath::Min(Multiplier, Row ? Row->SpeedMultiplier : 0.45f);
	}
	if (HasFracturedArm())
	{
		const FBharatInjuryRow* Row = BharatCharacterData::FindInjuryRow(Content, RowFractureArm);
		Multiplier = FMath::Min(Multiplier, Row ? Row->SpeedMultiplier : 1.f);
	}
	return FMath::Clamp(Multiplier, 0.f, 1.f);
}

bool UBharatInjuryComponent::BlocksSprint() const
{
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const FBharatInjuryRow* Leg = BharatCharacterData::FindInjuryRow(Content, RowFractureLeg);
	const FBharatInjuryRow* Arm = BharatCharacterData::FindInjuryRow(Content, RowFractureArm);
	return bDowned || (HasFracturedLeg() && (!Leg || Leg->bBlocksSprint)) || (HasFracturedArm() && Arm && Arm->bBlocksSprint);
}

bool UBharatInjuryComponent::BlocksTwoWheeler() const
{
	const UBharatContentSubsystem* Content = BharatCharacterData::GetContent(this);
	const FBharatInjuryRow* Leg = BharatCharacterData::FindInjuryRow(Content, RowFractureLeg);
	const FBharatInjuryRow* Arm = BharatCharacterData::FindInjuryRow(Content, RowFractureArm);
	return bDowned || (HasFracturedLeg() && (!Leg || Leg->bBlocksTwoWheeler)) || (HasFracturedArm() && Arm && Arm->bBlocksTwoWheeler);
}

bool UBharatInjuryComponent::BlocksAim() const
{
	const FBharatInjuryRow* Arm = BharatCharacterData::FindInjuryRow(BharatCharacterData::GetContent(this), RowFractureArm);
	return bDowned || (HasFracturedArm() && Arm && Arm->bBlocksAim);
}

float UBharatInjuryComponent::GetVisionBlur() const
{
	if (!HasHeadInjury())
	{
		return 0.f;
	}
	const FBharatInjuryRow* Row = BharatCharacterData::FindInjuryRow(BharatCharacterData::GetContent(this), RowHeadInjury);
	return FMath::Clamp(Row ? Row->VisionBlur : 0.5f, 0.f, 1.f);
}

int32 UBharatInjuryComponent::GetDownedSecondsLeft() const
{
	return bDowned ? static_cast<int32>(FMath::Max<int64>(0, DownedEndsAtUnix - NowUnix())) : 0;
}

bool UBharatInjuryComponent::CanChooseHospital() const
{
	return bDowned && NowUnix() >= GiveUpAllowedAtUnix;
}

int32 UBharatInjuryComponent::GetAmbulanceSecondsLeft() const
{
	return AmbulanceArrivesAtUnix > 0 ? static_cast<int32>(FMath::Max<int64>(0, AmbulanceArrivesAtUnix - NowUnix())) : 0;
}

bool UBharatInjuryComponent::IsMemoryLossActive() const
{
	return MemoryLossUntilUnix > 0 && NowUnix() < MemoryLossUntilUnix;
}

Inj::FTreatmentNeeds UBharatInjuryComponent::BuildTreatmentNeeds(bool bAmbulance) const
{
	Inj::FTreatmentNeeds Needs;
	Needs.bCollapsed = bDowned || bPendingHospital;
	Needs.bAmbulance = bAmbulance;
	for (const FBharatBodyPartState& Part : BodyParts)
	{
		// A bandaged wound still needs cleaning and stitching at the hospital.
		Needs.OpenWounds += (Part.Bleeding != EBharatBleedSeverity::None || Part.bBandaged) ? 1 : 0;
		Needs.Fractures += Part.bFractured ? 1 : 0;
		Needs.bHeadInjury = Needs.bHeadInjury || Part.bHeadInjury;
		const bool bCore = Part.Part == EBharatBodyPart::Torso || Part.Part == EBharatBodyPart::Head;
		Needs.bSevereTorsoOrHeadBleed = Needs.bSevereTorsoOrHeadBleed || (bCore && Part.Bleeding == EBharatBleedSeverity::Severe);
	}
	const UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	Needs.BloodVolume = AbilitySystem ? AbilitySystem->GetNumericAttribute(UBharatHealthAttributeSet::GetBloodVolumeAttribute()) : 100.0;
	return Needs;
}

TSharedRef<FJsonObject> UBharatInjuryComponent::SaveState() const
{
	const TSharedRef<FJsonObject> State = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Parts;
	for (const FBharatBodyPartState& Part : BodyParts)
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
	const UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem();
	if (AbilitySystem)
	{
		State->SetNumberField(TEXT("health"), AbilitySystem->GetNumericAttribute(UBharatHealthAttributeSet::GetHealthAttribute()));
		State->SetNumberField(TEXT("blood"), AbilitySystem->GetNumericAttribute(UBharatHealthAttributeSet::GetBloodVolumeAttribute()));
	}
	State->SetBoolField(TEXT("collapsed"), NeedsHospitalOnJoin());
	State->SetNumberField(TEXT("memory_loss_until"), static_cast<double>(MemoryLossUntilUnix));
	return State;
}

void UBharatInjuryComponent::LoadState(const FJsonObject& State)
{
	if (!HasAuthority())
	{
		return;
	}
	for (FBharatBodyPartState& Part : BodyParts)
	{
		const EBharatBodyPart Id = Part.Part;
		Part = FBharatBodyPartState();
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
			const FString PartId = BharatBackendJson::GetString(*Entry, TEXT("part"));
			for (FBharatBodyPartState& Part : BodyParts)
			{
				if (BodyPartId(Part.Part) != PartId)
				{
					continue;
				}
				Part.Bleeding = static_cast<EBharatBleedSeverity>(FMath::Clamp<int64>(BharatBackendJson::GetInt64(*Entry, TEXT("bleeding")), 0, 2));
				Part.bFractured = BharatBackendJson::GetBool(*Entry, TEXT("fractured"));
				Part.bHeadInjury = BharatBackendJson::GetBool(*Entry, TEXT("head_injury"));
				Part.bBandaged = BharatBackendJson::GetBool(*Entry, TEXT("bandaged"));
			}
		}
	}
	if (UBharatAbilitySystemComponent* AbilitySystem = GetAbilitySystem())
	{
		const float MaxHealth = AbilitySystem->GetNumericAttribute(UBharatHealthAttributeSet::GetMaxHealthAttribute());
		const float Health = FMath::Clamp(static_cast<float>(BharatBackendJson::GetNumber(State, TEXT("health"), MaxHealth)), 1.f, MaxHealth);
		const float Blood = FMath::Clamp(static_cast<float>(BharatBackendJson::GetNumber(State, TEXT("blood"), 100.0)), 0.f, 100.f);
		const TGuardValue<bool> Guard(bApplyingTreatment, true);
		AbilitySystem->ApplyBharatEffect(UBharatGE_Treatment::StaticClass(), {{BharatTags::Data_Health, Health}, {BharatTags::Data_Blood, Blood}}, FGameplayTagContainer());
	}
	MemoryLossUntilUnix = BharatBackendJson::GetInt64(State, TEXT("memory_loss_until"));
	// A character saved while down wakes in hospital: the game mode spawns them there and calls CompleteHospitalTreatment.
	if (BharatBackendJson::GetBool(State, TEXT("collapsed")))
	{
		bPendingHospital = true;
		bPendingByAmbulance = false;
		bPendingMemoryLoss = true;
	}
	RefreshBleedingEffect();
	RefreshConditionEffects();
	MarkChanged();
}

void UBharatInjuryComponent::NotifyOwner(const FText& Title, const FText& Body) const
{
	const ABharatCharacter* Character = GetBharatCharacter();
	APlayerController* Controller = Character ? Cast<APlayerController>(Character->GetOwningController()) : nullptr;
	if (!Controller)
	{
		return;
	}
	FBharatPhoneNotification Notification;
	Notification.App = PhoneAppHealth;
	Notification.Title = Title;
	Notification.Body = Body;
	UBharatPhoneComponent::PushNotification(Controller, Notification);
}

void UBharatInjuryComponent::MarkChanged()
{
	OnInjuriesChanged.Broadcast();
}

void UBharatInjuryComponent::OnRep_BodyParts()
{
	OnInjuriesChanged.Broadcast();
}

void UBharatInjuryComponent::OnRep_Downed()
{
	if (bDowned)
	{
		OnDowned.Broadcast();
	}
	else
	{
		OnRevived.Broadcast();
	}
	if (ABharatCharacter* Character = GetBharatCharacter())
	{
		Character->HandleDownedChanged(bDowned);
	}
}

#undef LOCTEXT_NAMESPACE
