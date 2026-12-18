// Copyright [Working title]. All rights reserved.

#include "Combat/BharatCombatComponent.h"

#include "Character/BharatCharacter.h"
#include "Combat/BharatBallisticsSubsystem.h"
#include "Combat/BharatCombatPreferences.h"
#include "Core/BharatCollision.h"
#include "Core/BharatComponentInjection.h"
#include "Core/BharatContentSubsystem.h"
#include "Core/BharatTypes.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Law/BharatEvidenceSubsystem.h"
#include "Law/BharatFactionComponent.h"
#include "Law/BharatGameplayHelpers.h"
#include "Law/BharatLawSubsystem.h"
#include "Law/BharatWantedComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "BharatCombat"

BHARAT_INJECT_COMPONENT(ABharatCharacter, UBharatCombatComponent, EBharatInjectWhere::Server);

namespace
{
	/** Fists are always available and need no inventory item. */
	const FName FistsId(TEXT("fists"));
	/** Police-issued reserve per issued firearm on duty: three magazines, refilled at each duty start. */
	constexpr int32 PoliceIssueMagazines = 3;

	using bharat::rules::EShotVerdict;
}

UBharatCombatComponent::UBharatCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

UBharatCombatComponent* UBharatCombatComponent::Get(const AActor* Actor)
{
	return Actor ? Actor->FindComponentByClass<UBharatCombatComponent>() : nullptr;
}

void UBharatCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// What others need to animate and judge you (a drawn weapon is visible); ammo and the wheel are the owner's.
	DOREPLIFETIME(UBharatCombatComponent, EquippedWeapon);
	DOREPLIFETIME(UBharatCombatComponent, bDrawn);
	DOREPLIFETIME(UBharatCombatComponent, bReloading);
	DOREPLIFETIME(UBharatCombatComponent, bAiming);
	DOREPLIFETIME(UBharatCombatComponent, bArmourWorn);
	DOREPLIFETIME_CONDITION(UBharatCombatComponent, AmmoInMagazine, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBharatCombatComponent, ReserveForEquipped, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBharatCombatComponent, OwnedWeapons, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UBharatCombatComponent, IssuedWeapons, COND_OwnerOnly);
}

void UBharatCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		RequestInventory();
	}
}

void UBharatCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReloadTimer);
		World->GetTimerManager().ClearTimer(InventoryRetry);
	}
	Super::EndPlay(EndPlayReason);
}

void UBharatCombatComponent::RequestInventory()
{
	const FString CharacterId = BharatGameplay::GetCharacterId(GetOwner());
	if (CharacterId.IsEmpty())
	{
		// A fresh body has no player yet (possession follows spawning). NPCs never get one, so stop asking after a while.
		if (bNpc || ++InventoryAttempts > 15)
		{
			return;
		}
		GetWorld()->GetTimerManager().SetTimer(InventoryRetry, FTimerDelegate::CreateUObject(this, &UBharatCombatComponent::RequestInventory), 2.f, false);
		return;
	}
	TWeakObjectPtr<UBharatCombatComponent> WeakThis(this);
	BharatGameplay::CallServerRpc(this, TEXT("srv_inventory_list"), BharatGameplay::CharacterPayload(CharacterId), FBharatRpcComplete::CreateLambda([WeakThis](const FBharatRpcResult& Result)
	{
		UBharatCombatComponent* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		if (!Result.bOk || !Result.Payload.IsValid())
		{
			UE_LOG(LogBharatCombat, Warning, TEXT("srv_inventory_list failed (%s): no owned weapons this session"), *Result.Reason);
			return;
		}
		const FBharatCombatRulesRow& Rules = BharatCombat::GetCombatRules(Self);
		const UBharatContentSubsystem* Content = BharatGameplay::GetContent(Self);
		TSet<FName> AmmoItems;
		if (Content)
		{
			for (const FBharatFirearmRow* Row : Content->GetAllRows<FBharatFirearmRow>(BharatCombatTables::Firearms))
			{
				AmmoItems.Add(FName(*Row->AmmoItem));
			}
		}
		TArray<FName> Weapons;
		TMap<FName, int32> Ammo;
		bool bVest = false;
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (Result.Payload->TryGetArrayField(TEXT("items"), Items) && Items)
		{
			for (const TSharedPtr<FJsonValue>& Value : *Items)
			{
				const TSharedPtr<FJsonObject>* Item = nullptr;
				if (!Value.IsValid() || !Value->TryGetObject(Item) || !Item)
				{
					continue;
				}
				FString ItemId;
				double Quantity = 0.0;
				(*Item)->TryGetStringField(TEXT("item_id"), ItemId);
				(*Item)->TryGetNumberField(TEXT("quantity"), Quantity);
				const FName Id(*ItemId);
				if (Quantity <= 0.0 || Id.IsNone())
				{
					continue;
				}
				if (BharatCombat::FindFirearm(Self, Id) || BharatCombat::FindMelee(Self, Id))
				{
					Weapons.AddUnique(Id);
				}
				else if (AmmoItems.Contains(Id))
				{
					Ammo.Add(Id, FMath::RoundToInt(Quantity));
				}
				else if (ItemId == Rules.ArmourItem)
				{
					bVest = true;
				}
			}
		}
		Self->SetInventory(Weapons, Ammo, bVest);
	}));
}

void UBharatCombatComponent::SetInventory(const TArray<FName>& Weapons, const TMap<FName, int32>& AmmoByItem, bool bHasVest)
{
	OwnedWeapons = Weapons;
	Reserve = AmmoByItem;
	bArmourWorn = bHasVest;
	if (bHasVest && Armour.Durability <= 0.0)
	{
		Armour.bWorn = true;
		Armour.Durability = BharatCombat::GetCombatRules(this).ArmourDurability;
	}
	Armour.bWorn = bHasVest;
	if (bDrawn && !IsWeaponAvailable(EquippedWeapon))
	{
		Holster();
	}
	RefreshReserve();
}

void UBharatCombatComponent::SetNpcArmed(const TArray<FName>& Weapons)
{
	bNpc = true;
	IssuedWeapons = Weapons;
	for (const FName& Weapon : Weapons)
	{
		if (const FBharatFirearmRow* Row = BharatCombat::FindFirearm(this, Weapon))
		{
			MagazineByWeapon.Add(Weapon, Row->Magazine);
		}
	}
}

bool UBharatCombatComponent::IsWeaponAvailable(FName WeaponId) const
{
	return WeaponId == FistsId || OwnedWeapons.Contains(WeaponId) || IssuedWeapons.Contains(WeaponId);
}

TArray<FName> UBharatCombatComponent::GetAvailableWeapons() const
{
	TArray<FName> Out = IssuedWeapons;
	for (const FName& Weapon : OwnedWeapons)
	{
		Out.AddUnique(Weapon);
	}
	return Out;
}

bool UBharatCombatComponent::HasFirearmDrawn() const
{
	return bDrawn && BharatCombat::FindFirearm(this, EquippedWeapon) != nullptr;
}

int32 UBharatCombatComponent::GetReserve(FName WeaponId, FName AmmoItem) const
{
	if (bNpc)
	{
		return TNumericLimits<int32>::Max() / 2;
	}
	// Armoury rounds only feed the issued weapon: they never mix with ammo the player bought.
	const int32* Found = IssuedWeapons.Contains(WeaponId) ? IssuedReserve.Find(WeaponId) : Reserve.Find(AmmoItem);
	return Found ? *Found : 0;
}

void UBharatCombatComponent::RefreshReserve()
{
	const FBharatFirearmRow* Row = BharatCombat::FindFirearm(this, EquippedWeapon);
	ReserveForEquipped = Row ? FMath::Min(GetReserve(EquippedWeapon, FName(*Row->AmmoItem)), 9999) : 0;
	AmmoInMagazine = Row ? MagazineByWeapon.FindRef(EquippedWeapon) : 0;
	OnAmmoChanged.Broadcast(AmmoInMagazine, ReserveForEquipped);
}

bharat::rules::ECarryVerdict UBharatCombatComponent::EvaluateCarryFor(FName WeaponId) const
{
	bharat::rules::FCarryFacts Facts;
	if (const FBharatFirearmRow* Row = BharatCombat::FindFirearm(this, WeaponId))
	{
		Facts.bCivilianLicensable = Row->bCivilianLicensable;
		Facts.bPoliceIssue = Row->bPoliceIssue;
		Facts.MinPoliceRank = Row->MinPoliceRank;
	}
	else if (const FBharatMeleeRow* Melee = BharatCombat::FindMelee(this, WeaponId))
	{
		// Melee needs no licence; police-only melee (the lathi) is only for police.
		if (!Melee->bPoliceIssue)
		{
			return bharat::rules::ECarryVerdict::Allowed;
		}
		Facts.bPoliceIssue = true;
	}
	else
	{
		return WeaponId == FistsId ? bharat::rules::ECarryVerdict::Allowed : bharat::rules::ECarryVerdict::Prohibited;
	}
	if (bNpc)
	{
		return bharat::rules::ECarryVerdict::Allowed;
	}
	if (const FBharatPlayerProfile* Profile = BharatGameplay::GetProfile(GetOwner()))
	{
		Facts.bHasWeaponLicence = Profile->bHasWeaponLicence;
	}
	if (const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(GetOwner()))
	{
		Facts.bIsPolice = Faction->GetFaction() == EBharatFaction::Police;
		Facts.bOnDuty = Faction->IsOnDuty();
		Facts.PoliceRank = Faction->GetRank();
	}
	return bharat::rules::EvaluateCarry(Facts);
}

void UBharatCombatComponent::FindIllegalWeapons(TArray<FName>& OutWeapons) const
{
	for (const FName& Weapon : OwnedWeapons)
	{
		if (bharat::rules::IsCarryCrime(EvaluateCarryFor(Weapon)))
		{
			OutWeapons.Add(Weapon);
		}
	}
}

void UBharatCombatComponent::ConfiscateWeapons(const TArray<FName>& Weapons)
{
	const FString CharacterId = BharatGameplay::GetCharacterId(GetOwner());
	for (const FName& Weapon : Weapons)
	{
		if (OwnedWeapons.Remove(Weapon) > 0 && !CharacterId.IsEmpty())
		{
			// Seized items leave the inventory through the ledger (the backend is the authority for items).
			TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(CharacterId);
			Payload->SetStringField(TEXT("item_id"), Weapon.ToString());
			Payload->SetNumberField(TEXT("quantity"), 1);
			BharatGameplay::CallServerRpc(this, TEXT("srv_item_consume"), Payload, FBharatRpcComplete::CreateLambda([Weapon](const FBharatRpcResult& Result)
			{
				UE_CLOG(!Result.bOk, LogBharatCombat, Warning, TEXT("Seizing %s failed: %s"), *Weapon.ToString(), *Result.Reason);
			}));
		}
		MagazineByWeapon.Remove(Weapon);
	}
	if (bDrawn && !IsWeaponAvailable(EquippedWeapon))
	{
		Holster();
	}
}

void UBharatCombatComponent::SetPoliceLoadout(bool bOnDuty, int32 Rank)
{
	IssuedWeapons.Reset();
	IssuedReserve.Reset();
	if (bOnDuty)
	{
		if (const UBharatContentSubsystem* Content = BharatGameplay::GetContent(this))
		{
			for (const FBharatFirearmRow* Row : Content->GetAllRows<FBharatFirearmRow>(BharatCombatTables::Firearms))
			{
				if (Row->bPoliceIssue && Rank >= Row->MinPoliceRank)
				{
					const FName Id(*Row->Id);
					IssuedWeapons.Add(Id);
					MagazineByWeapon.Add(Id, Row->Magazine);
					// Duty ammo is issued by the armoury, not bought: it never touches the ledger.
					IssuedReserve.Add(Id, Row->Magazine * PoliceIssueMagazines);
				}
			}
			for (const FBharatMeleeRow* Row : Content->GetAllRows<FBharatMeleeRow>(BharatCombatTables::Melee))
			{
				if (Row->bPoliceIssue)
				{
					IssuedWeapons.Add(FName(*Row->Id));
				}
			}
		}
	}
	if (bDrawn && !IsWeaponAvailable(EquippedWeapon))
	{
		Holster();
	}
	RefreshReserve();
}

bool UBharatCombatComponent::AuthorityDraw(FName WeaponId)
{
	if (!CanFight() || !IsWeaponAvailable(WeaponId))
	{
		return false;
	}
	UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	const bool bFirearm = BharatCombat::FindFirearm(this, WeaponId) != nullptr;
	if (bFirearm && Law && Law->IsInSafeZone(GetOwner()->GetActorLocation()))
	{
		BharatGameplay::Notify(GetOwner(), TEXT("Police"), LOCTEXT("SafeZoneTitle", "Safe zone"), LOCTEXT("SafeZoneDraw", "Weapons stay holstered here."));
		return false;
	}
	const bharat::rules::ECarryVerdict Carry = EvaluateCarryFor(WeaponId);
	if (Carry == bharat::rules::ECarryVerdict::PoliceOnly && !bNpc)
	{
		// The carbine and the lathi stay in the armoury for anyone below the rank.
		const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(GetOwner());
		if (Faction && Faction->GetFaction() == EBharatFaction::Police)
		{
			BharatGameplay::Notify(GetOwner(), TEXT("Police"), LOCTEXT("RankTitle", "Armoury"), LOCTEXT("RankBody", "Your rank does not allow this weapon."));
			return false;
		}
	}
	EquippedWeapon = WeaponId;
	bDrawn = true;
	bReloading = false;
	DrawReadyTime = GetWorld()->GetTimeSeconds() + FBharatTuning::Get(this, TEXT("combat.holster_seconds"));
	Recoil = bharat::rules::FRecoilState();
	RefreshReserve();
	OnWeaponChanged.Broadcast(EquippedWeapon, bDrawn);

	// Drawing a weapon you may not carry in front of police is the unlicensed_weapon crime.
	if (bharat::rules::IsCarryCrime(Carry) && Law && !bNpc)
	{
		const FVector Eyes = BharatGameplay::EyeLocation(GetOwner());
		const float SightCm = FBharatTuning::Get(this, TEXT("law.police_sight_m")) * 100.f;
		if (UBharatWantedComponent::IsSeenByAny(GetWorld(), Eyes, GetOwner(), Law->GetAllPolicePawns(), SightCm))
		{
			Law->ReportCrime(Cast<APawn>(GetOwner()), TEXT("unlicensed_weapon"), GetOwner()->GetActorLocation());
		}
	}
	return true;
}

void UBharatCombatComponent::Holster()
{
	if (!bDrawn && !bReloading)
	{
		return;
	}
	if (BharatCombat::FindFirearm(this, EquippedWeapon))
	{
		MagazineByWeapon.Add(EquippedWeapon, AmmoInMagazine);
	}
	bDrawn = false;
	bReloading = false;
	bAiming = false;
	GetWorld()->GetTimerManager().ClearTimer(ReloadTimer);
	OnWeaponChanged.Broadcast(EquippedWeapon, bDrawn);
}

void UBharatCombatComponent::HolsterForSafeZone()
{
	if (HasFirearmDrawn())
	{
		Holster();
		BharatGameplay::Notify(GetOwner(), TEXT("Police"), LOCTEXT("SafeZoneTitle", "Safe zone"), LOCTEXT("SafeZoneHolster", "You put your weapon away. No weapons here."));
	}
}

bool UBharatCombatComponent::CanFight() const
{
	const ABharatCharacter* Body = Cast<ABharatCharacter>(GetOwner());
	return !bRestrained && !(Body && Body->IsDowned());
}

void UBharatCombatComponent::SetRestrained(bool bInRestrained)
{
	bRestrained = bInRestrained;
	if (bRestrained)
	{
		Holster();
	}
}

void UBharatCombatComponent::OnRep_Weapon()
{
	OnWeaponChanged.Broadcast(EquippedWeapon, bDrawn);
}

void UBharatCombatComponent::OnRep_Ammo()
{
	OnAmmoChanged.Broadcast(AmmoInMagazine, ReserveForEquipped);
}

FVector UBharatCombatComponent::GetAimDirection() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn ? Pawn->GetBaseAimRotation().Vector() : GetOwner()->GetActorForwardVector();
}

void UBharatCombatComponent::ReportRejected(EShotVerdict Verdict)
{
	ClientShotRejected(FName(bharat::rules::ShotVerdictName(Verdict)));
	// Ordinary misses of rate or ammo happen with lag; only geometry lies count towards the moderation flag.
	if (Verdict != EShotVerdict::AimDeviation && Verdict != EShotVerdict::MuzzleTooFar && Verdict != EShotVerdict::FireRate)
	{
		return;
	}
	const int32 Threshold = FMath::Max(1, FBharatTuning::GetInt(this, TEXT("combat.suspicious_shots_flag")));
	if (++RejectedShots % Threshold == 0)
	{
		const FString CharacterId = BharatGameplay::GetCharacterId(GetOwner());
		if (!CharacterId.IsEmpty())
		{
			TSharedRef<FJsonObject> Payload = BharatGameplay::CharacterPayload(CharacterId);
			Payload->SetStringField(TEXT("kind"), TEXT("hit_validation"));
			Payload->SetStringField(TEXT("ref"), FString::Printf(TEXT("%s x%d"), ANSI_TO_TCHAR(bharat::rules::ShotVerdictName(Verdict)), RejectedShots));
			BharatGameplay::CallServerRpc(this, TEXT("srv_heat_event"), Payload, FBharatRpcComplete());
		}
		UE_LOG(LogBharatCombat, Warning, TEXT("%s: %d rejected shots (last %hs)"), *GetNameSafe(GetOwner()), RejectedShots, bharat::rules::ShotVerdictName(Verdict));
	}
}

EShotVerdict UBharatCombatComponent::AuthorityFire(const FVector& MuzzleCm, const FVector& Direction, double ViewTimeS, bool bSkipClientChecks)
{
	const FBharatFirearmRow* Row = BharatCombat::FindFirearm(this, EquippedWeapon);
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	if (!Row || !bDrawn || !CanFight() || Now < DrawReadyTime)
	{
		return EShotVerdict::NoAmmo;
	}
	if (bReloading)
	{
		return EShotVerdict::Reloading;
	}
	if (AmmoInMagazine <= 0)
	{
		return EShotVerdict::NoAmmo;
	}
	const UBharatLawSubsystem* Law = World->GetSubsystem<UBharatLawSubsystem>();
	if (Law && Law->IsInSafeZone(GetOwner()->GetActorLocation()))
	{
		HolsterForSafeZone();
		return EShotVerdict::SafeZone;
	}
	const bharat::rules::FFirearmStats Stats = BharatCombat::ToStats(*Row);
	if (!bharat::rules::TryConsumeShot(FireRate, Stats.Rpm, Now, FBharatTuning::Get(this, TEXT("combat.fire_burst_capacity"))))
	{
		return EShotVerdict::FireRate;
	}
	// Recoil recovers between shots, so the allowance shrinks again when the player waits.
	if (Recoil.LastShotS >= 0.0)
	{
		bharat::rules::RecoverRecoil(Recoil, Stats, Now - Recoil.LastShotS);
	}
	if (!bSkipClientChecks)
	{
		const FVector Eyes = BharatGameplay::EyeLocation(GetOwner());
		if (FVector::Dist(MuzzleCm, Eyes) > FBharatTuning::Get(this, TEXT("combat.muzzle_tolerance_cm")) || !BharatGameplay::HasLineOfSight(World, Eyes, MuzzleCm, GetOwner(), nullptr))
		{
			// The second check stops a claimed muzzle on the far side of a thin wall.
			return EShotVerdict::MuzzleTooFar;
		}
		const double Allowed = bharat::rules::AllowedAimDeviationDeg(Stats, bAiming, Recoil, FBharatTuning::Get(this, TEXT("combat.aim_tolerance_deg")));
		if (bharat::rules::AngleBetweenDeg(BharatCombat::ToVec(Direction), BharatCombat::ToVec(GetAimDirection())) > Allowed)
		{
			return EShotVerdict::AimDeviation;
		}
	}

	--AmmoInMagazine;
	MagazineByWeapon.Add(EquippedWeapon, AmmoInMagazine);
	bharat::rules::ApplyShotRecoil(Recoil, Stats, Now, static_cast<uint32>(GetUniqueID()) ^ static_cast<uint32>(Recoil.ShotIndex * 2654435761u));

	const double ClampedView = bharat::rules::ClampRewindTime(Now, ViewTimeS);
	UBharatBallisticsSubsystem* Ballistics = World->GetSubsystem<UBharatBallisticsSubsystem>();
	const float SpreadDeg = static_cast<float>(bAiming ? Stats.SpreadAdsDeg : Stats.SpreadHipDeg);
	FRandomStream Stream(static_cast<int32>(GetUniqueID() * 31 + Recoil.ShotIndex));
	for (int32 Pellet = 0; Pellet < Stats.Pellets && Ballistics; ++Pellet)
	{
		// Pellet spread is rolled on the server; a single bullet follows the validated client direction.
		const FVector Dir = Stats.Pellets > 1 ? Stream.VRandCone(Direction, FMath::DegreesToRadians(SpreadDeg)) : Direction;
		Ballistics->Launch(Cast<APawn>(GetOwner()), EquippedWeapon, Stats, MuzzleCm, Dir, ClampedView);
	}
	if (UBharatEvidenceSubsystem* Evidence = World->GetSubsystem<UBharatEvidenceSubsystem>())
	{
		Evidence->RecordCasing(Cast<APawn>(GetOwner()), EquippedWeapon, GetOwner()->GetActorLocation());
	}
	OnAmmoChanged.Broadcast(AmmoInMagazine, ReserveForEquipped);
	return EShotVerdict::Accepted;
}

EShotVerdict UBharatCombatComponent::AuthorityFireAt(const FVector& TargetPoint, float InaccuracyDeg)
{
	const FVector Muzzle = BharatGameplay::EyeLocation(GetOwner());
	const FVector Dir = FMath::VRandCone((TargetPoint - Muzzle).GetSafeNormal(), FMath::DegreesToRadians(FMath::Max(0.f, InaccuracyDeg)));
	if (AmmoInMagazine <= 0 && !bReloading)
	{
		ServerReload_Implementation();
	}
	return AuthorityFire(Muzzle, Dir, GetWorld()->GetTimeSeconds(), true);
}

void UBharatCombatComponent::ApplyFirearmHit(APawn* Shooter, APawn* Target, FName WeaponId, const bharat::rules::FFirearmStats& Stats, double DistanceM,
	bharat::rules::EBodyRegion Region, bool bLeft, double DamageScale, const FVector& HitLocation)
{
	ABharatCharacter* Character = Cast<ABharatCharacter>(Target);
	UWorld* World = Target ? Target->GetWorld() : nullptr;
	if (!Character || !World || Character->IsDowned())
	{
		return;
	}
	UBharatLawSubsystem* Law = World->GetSubsystem<UBharatLawSubsystem>();
	if (!Law || !Law->CanPlayerHarm(Shooter, Target))
	{
		return; // history policy, new-player protection or a safe zone: the bullet does nothing, not even to the vest
	}
	const FBharatCombatRulesRow& Rules = BharatCombat::GetCombatRules(Target);
	UBharatCombatComponent* TargetCombat = Get(Target);
	bharat::rules::FArmourState NoArmour;
	bharat::rules::FArmourState& ArmourState = TargetCombat ? TargetCombat->Armour : NoArmour;
	bharat::rules::FInjuryTuning Injury;
	Injury.LimbFractureDamageRef = FBharatTuning::Get(Target, TEXT("combat.limb_fracture_damage_ref"));
	const bharat::rules::FHitOutcome Outcome = bharat::rules::ResolveFirearmHit(Stats, DistanceM, Region, ArmourState,
		BharatCombat::ToArmourRules(Rules), BharatCombat::ToMultipliers(Rules), DamageScale, Injury);
	if (Outcome.bArmourInvolved)
	{
		bharat::rules::WearArmour(ArmourState, Outcome);
		if (TargetCombat && !ArmourState.Protects() && TargetCombat->bArmourWorn)
		{
			// A vest worn to zero is gone: the backend removes the item.
			TargetCombat->bArmourWorn = false;
			const FString TargetId = BharatGameplay::GetCharacterId(Target);
			if (!TargetId.IsEmpty())
			{
				TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(TargetId);
				Payload->SetStringField(TEXT("item_id"), Rules.ArmourItem);
				Payload->SetNumberField(TEXT("quantity"), 1);
				BharatGameplay::CallServerRpc(Target, TEXT("srv_item_consume"), Payload, FBharatRpcComplete());
			}
		}
	}

	FBharatDamageEvent Event;
	Event.BodyPart = BharatCombat::ToBodyPart(Region, bLeft);
	Event.Kind = Stats.Pellets > 1 ? EBharatDamageKind::Pellet : EBharatDamageKind::Bullet;
	Event.Damage = static_cast<float>(Outcome.Damage);
	Event.BleedChance = static_cast<float>(Outcome.BleedChance);
	Event.FractureChance = static_cast<float>(Outcome.FractureChance);
	Event.bStoppedByArmour = Outcome.bStoppedByArmour;
	Event.Instigator = Shooter;
	Event.SourceId = WeaponId;
	Event.HitLocation = HitLocation;
	Law->DealDamage(Shooter, Character, Event);
	const bool bDowned = Character->IsDowned();

	if (!Shooter)
	{
		return;
	}
	if (UBharatWantedComponent* ShooterWanted = UBharatWantedComponent::Get(Shooter))
	{
		ShooterWanted->NoteAggression(Target);
	}
	// Crime: lawful police force against a wanted suspect is not a crime; everything else is.
	const UBharatFactionComponent* ShooterFaction = UBharatFactionComponent::Get(Shooter);
	const UBharatCombatComponent* ShooterCombat = Get(Shooter);
	const bool bShooterPolice = (ShooterFaction && ShooterFaction->IsPoliceOnDuty()) || (ShooterCombat && ShooterCombat->bNpc);
	const int32 TargetFir = Law->GetFirLevel(Target);
	if (bShooterPolice && TargetFir >= 2)
	{
		if (bDowned && BharatGameplay::IsPlayerPawn(Shooter) && BharatGameplay::IsPlayerPawn(Target))
		{
			Law->HandlePlayerDowned(Shooter, Target);
		}
		return;
	}
	const UBharatFactionComponent* TargetFaction = UBharatFactionComponent::Get(Target);
	const UBharatCombatComponent* TargetCombatConst = TargetCombat;
	const bool bTargetPolice = (TargetFaction && TargetFaction->IsPoliceOnDuty()) || (TargetCombatConst && TargetCombatConst->bNpc);
	FName Crime = bTargetPolice ? FName(TEXT("shooting_police")) : FName(TEXT("shooting_civilian"));
	if (bDowned && !bTargetPolice)
	{
		Crime = TEXT("murder");
	}
	if (BharatGameplay::IsPlayerPawn(Shooter))
	{
		Law->ReportCrime(Shooter, Crime, HitLocation, Target);
	}
	if (bDowned && BharatGameplay::IsPlayerPawn(Shooter) && BharatGameplay::IsPlayerPawn(Target))
	{
		Law->HandlePlayerDowned(Shooter, Target);
	}
}

bool UBharatCombatComponent::AuthorityMelee(APawn* Target)
{
	const FName WeaponId = bDrawn && BharatCombat::FindMelee(this, EquippedWeapon) ? EquippedWeapon : FistsId;
	const FBharatMeleeRow* Row = BharatCombat::FindMelee(this, WeaponId);
	ABharatCharacter* Character = Cast<ABharatCharacter>(Target);
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	if (!Row || !Character || Target == GetOwner() || !CanFight() || Character->IsDowned() || Now - LastMeleeTime < Row->CooldownS)
	{
		return false;
	}
	const float Distance = FVector::Dist(GetOwner()->GetActorLocation(), Target->GetActorLocation());
	if (!bharat::rules::IsMeleeInReach(Row->RangeCm, Distance, FBharatTuning::Get(this, TEXT("combat.melee_tolerance_cm"))))
	{
		return false;
	}
	if (!BharatGameplay::HasLineOfSight(World, BharatGameplay::EyeLocation(GetOwner()), BharatGameplay::EyeLocation(Target), GetOwner(), Target))
	{
		return false;
	}
	UBharatLawSubsystem* Law = World->GetSubsystem<UBharatLawSubsystem>();
	if (!Law || !Law->CanPlayerHarm(Cast<APawn>(GetOwner()), Target))
	{
		return false;
	}
	LastMeleeTime = Now;
	const FBharatCombatRulesRow& Rules = BharatCombat::GetCombatRules(this);
	const bharat::rules::FHitOutcome Outcome = bharat::rules::ResolveMeleeHit(Row->Damage, bharat::rules::EBodyRegion::Torso,
		BharatCombat::ToMultipliers(Rules), Row->BleedChancePercent, Row->FractureChancePercent);
	FBharatDamageEvent Event;
	Event.BodyPart = EBharatBodyPart::Torso;
	Event.Kind = EBharatDamageKind::Melee;
	Event.Damage = static_cast<float>(Outcome.Damage);
	Event.BleedChance = static_cast<float>(Outcome.BleedChance);
	Event.FractureChance = static_cast<float>(Outcome.FractureChance);
	Event.Instigator = GetOwner();
	Event.SourceId = WeaponId;
	Event.HitLocation = Target->GetActorLocation();
	Law->DealDamage(Cast<APawn>(GetOwner()), Character, Event);

	if (UBharatWantedComponent* Wanted = UBharatWantedComponent::Get(GetOwner()))
	{
		Wanted->NoteAggression(Target);
	}
	const UBharatFactionComponent* Faction = UBharatFactionComponent::Get(GetOwner());
	const bool bLawful = (bNpc || (Faction && Faction->IsPoliceOnDuty())) && Law->GetFirLevel(Target) >= 1;
	if (!bLawful && BharatGameplay::IsPlayerPawn(GetOwner()))
	{
		Law->ReportCrime(Cast<APawn>(GetOwner()), Character->IsDowned() ? FName(TEXT("murder")) : FName(TEXT("assault")), Target->GetActorLocation(), Target);
	}
	if (Character->IsDowned() && BharatGameplay::IsPlayerPawn(GetOwner()) && BharatGameplay::IsPlayerPawn(Target))
	{
		Law->HandlePlayerDowned(Cast<APawn>(GetOwner()), Target);
	}
	return true;
}

void UBharatCombatComponent::FinishReload()
{
	const FBharatFirearmRow* Row = BharatCombat::FindFirearm(this, EquippedWeapon);
	bReloading = false;
	if (!Row || !bDrawn)
	{
		return;
	}
	const FName AmmoItem(*Row->AmmoItem);
	const int32 Missing = Row->Magazine - AmmoInMagazine;
	// Shotguns load one shell at a time; everything else swaps the magazine.
	const int32 Rounds = FMath::Min(Row->bReloadPerRound ? 1 : Missing, GetReserve(EquippedWeapon, AmmoItem));
	if (Rounds <= 0)
	{
		return;
	}
	AmmoInMagazine += Rounds;
	MagazineByWeapon.Add(EquippedWeapon, AmmoInMagazine);
	const bool bIssued = IssuedWeapons.Contains(EquippedWeapon);
	if (!bNpc)
	{
		int32& Left = bIssued ? IssuedReserve.FindOrAdd(EquippedWeapon) : Reserve.FindOrAdd(AmmoItem);
		Left = FMath::Max(0, Left - Rounds);
	}
	if (!bNpc && !bIssued)
	{
		const FString CharacterId = BharatGameplay::GetCharacterId(GetOwner());
		TSharedRef<FJsonObject> Payload = BharatGameplay::KeyedPayload(CharacterId);
		Payload->SetStringField(TEXT("item_id"), Row->AmmoItem);
		Payload->SetNumberField(TEXT("quantity"), Rounds);
		TWeakObjectPtr<UBharatCombatComponent> WeakThis(this);
		const FName Weapon = EquippedWeapon;
		BharatGameplay::CallServerRpc(this, TEXT("srv_item_consume"), Payload, FBharatRpcComplete::CreateLambda([WeakThis, Weapon, Rounds](const FBharatRpcResult& Result)
		{
			UBharatCombatComponent* Self = WeakThis.Get();
			if (!Self || Result.bOk)
			{
				return;
			}
			// The ledger refused (no such ammo): take the rounds back out so ammo stays backend-authoritative.
			UE_LOG(LogBharatCombat, Warning, TEXT("srv_item_consume for ammo failed (%s); unloading %d rounds"), *Result.Reason, Rounds);
			int32& Mag = Self->MagazineByWeapon.FindOrAdd(Weapon);
			Mag = FMath::Max(0, Mag - Rounds);
			if (Self->EquippedWeapon == Weapon)
			{
				Self->AmmoInMagazine = Mag;
			}
			Self->RequestInventory();
		}));
	}
	RefreshReserve();
	if (Row->bReloadPerRound && AmmoInMagazine < Row->Magazine && GetReserve(EquippedWeapon, AmmoItem) > 0)
	{
		ServerReload_Implementation();
	}
}

// ---------------------------------------------------------------- RPCs

bool UBharatCombatComponent::ServerDraw_Validate(FName) { return true; }
void UBharatCombatComponent::ServerDraw_Implementation(FName WeaponId)
{
	if (bDrawn && EquippedWeapon != WeaponId)
	{
		Holster();
	}
	AuthorityDraw(WeaponId);
}

bool UBharatCombatComponent::ServerHolster_Validate() { return true; }
void UBharatCombatComponent::ServerHolster_Implementation()
{
	Holster();
}

bool UBharatCombatComponent::ServerSetAiming_Validate(bool) { return true; }
void UBharatCombatComponent::ServerSetAiming_Implementation(bool bInAiming)
{
	bAiming = bInAiming && bDrawn;
}

bool UBharatCombatComponent::ServerReload_Validate() { return true; }
void UBharatCombatComponent::ServerReload_Implementation()
{
	const FBharatFirearmRow* Row = BharatCombat::FindFirearm(this, EquippedWeapon);
	if (!Row || !bDrawn || bReloading || AmmoInMagazine >= Row->Magazine || GetReserve(EquippedWeapon, FName(*Row->AmmoItem)) <= 0)
	{
		return;
	}
	bReloading = true;
	const float Seconds = Row->bReloadPerRound ? Row->ReloadS / FMath::Max(1, Row->Magazine) : Row->ReloadS;
	GetWorld()->GetTimerManager().SetTimer(ReloadTimer, FTimerDelegate::CreateUObject(this, &UBharatCombatComponent::FinishReload), FMath::Max(0.05f, Seconds), false);
}

bool UBharatCombatComponent::ServerFire_Validate(FVector_NetQuantize, FVector_NetQuantizeNormal Direction, double ClientViewTime)
{
	return FMath::IsFinite(ClientViewTime) && !Direction.ContainsNaN();
}

void UBharatCombatComponent::ServerFire_Implementation(FVector_NetQuantize MuzzleCm, FVector_NetQuantizeNormal Direction, double ClientViewTime)
{
	const EShotVerdict Verdict = AuthorityFire(MuzzleCm, Direction.GetSafeNormal(), ClientViewTime, false);
	if (Verdict != EShotVerdict::Accepted)
	{
		ReportRejected(Verdict);
	}
}

bool UBharatCombatComponent::ServerMelee_Validate(APawn*) { return true; }
void UBharatCombatComponent::ServerMelee_Implementation(APawn* Target)
{
	AuthorityMelee(Target);
}

void UBharatCombatComponent::ClientShotRejected_Implementation(FName Verdict)
{
	OnShotRejected.Broadcast(Verdict);
}

bool UBharatCombatComponent::ServerRefreshInventory_Validate() { return true; }
void UBharatCombatComponent::ServerRefreshInventory_Implementation()
{
	// One backend read every few seconds per player is enough for shopping and stops a client from flooding Nakama.
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastInventoryRequest >= 3.0)
	{
		LastInventoryRequest = Now;
		RequestInventory();
	}
	else if (!GetWorld()->GetTimerManager().IsTimerActive(InventoryRetry))
	{
		GetWorld()->GetTimerManager().SetTimer(InventoryRetry, FTimerDelegate::CreateUObject(this, &UBharatCombatComponent::RequestInventory), 3.f, false);
	}
}

bool UBharatCombatComponent::PullTrigger()
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	const FBharatFirearmRow* Row = BharatCombat::FindFirearm(this, EquippedWeapon);
	if (!Controller || !Controller->IsLocalController() || !Row || !bDrawn || bReloading || AmmoInMagazine <= 0)
	{
		return false;
	}
	const bharat::rules::FFirearmStats Stats = BharatCombat::ToStats(*Row);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LocalRecoil.LastShotS < bharat::rules::ShotIntervalS(Stats) && LocalRecoil.LastShotS >= 0.0)
	{
		return false;
	}
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const double ViewTime = GameState ? GameState->GetServerWorldTimeSeconds() : Now;
	const FVector Muzzle = BharatGameplay::EyeLocation(Pawn);
	const float SpreadDeg = static_cast<float>(bAiming ? Stats.SpreadAdsDeg : Stats.SpreadHipDeg);
	// Pellet weapons get their cone on the server, so only single bullets are scattered here.
	const FVector Direction = Stats.Pellets > 1 ? GetAimDirection() : FMath::VRandCone(GetAimDirection(), FMath::DegreesToRadians(SpreadDeg));
	ServerFire(Muzzle, Direction, ViewTime);

	// The kick turns the camera; the control rotation replicates, so the server's aim check moves with it.
	if (LocalRecoil.LastShotS >= 0.0)
	{
		bharat::rules::RecoverRecoil(LocalRecoil, Stats, Now - LocalRecoil.LastShotS);
	}
	const bharat::rules::FRecoilKick Kick = bharat::rules::RecoilKickForShot(Stats, LocalRecoil.ShotIndex, static_cast<uint32>(GetUniqueID()));
	bharat::rules::ApplyShotRecoil(LocalRecoil, Stats, Now, static_cast<uint32>(GetUniqueID()));
	Controller->SetControlRotation(Controller->GetControlRotation() + FRotator(Kick.PitchDeg, Kick.YawDeg, 0.0));
	return true;
}

// ---------------------------------------------------------------- Touch helpers (owning client)

namespace
{
	const UBharatCombatPreferences* GetPrefs(const AActor* Owner)
	{
		const APawn* Pawn = Cast<APawn>(Owner);
		const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
		const ULocalPlayer* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
		return LocalPlayer ? LocalPlayer->GetSubsystem<UBharatCombatPreferences>() : nullptr;
	}
}

FRotator UBharatCombatComponent::ComputeAimAssist(float DeltaSeconds) const
{
	const UBharatCombatPreferences* Prefs = GetPrefs(GetOwner());
	if (!Prefs || Prefs->GetPrefs().AimAssistStrength <= 0.f || !HasFirearmDrawn())
	{
		return FRotator::ZeroRotator;
	}
	const FVector Eyes = BharatGameplay::EyeLocation(GetOwner());
	const FRotator Aim = Cast<APawn>(GetOwner())->GetBaseAimRotation();
	const float MaxM = FBharatTuning::Get(this, TEXT("combat.aim_assist_max_m"));
	const float ConeDeg = FBharatTuning::Get(this, TEXT("combat.aim_assist_cone_deg"));
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BharatAimAssist), false, GetOwner());
	GetWorld()->OverlapMultiByObjectType(Overlaps, Eyes, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(MaxM * 100.f), Params);
	float BestAngle = ConeDeg;
	FRotator Best = FRotator::ZeroRotator;
	float BestDistM = 0.f;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const APawn* Other = Cast<APawn>(Overlap.GetActor());
		const ABharatCharacter* Character = Cast<ABharatCharacter>(Other);
		if (!Character || Character->IsDowned())
		{
			continue;
		}
		const FVector Chest = Other->GetActorLocation() + FVector(0, 0, 30.f);
		const FRotator To = (Chest - Eyes).Rotation();
		const FRotator Delta = (To - Aim).GetNormalized();
		const float Angle = FMath::Sqrt(FMath::Square(Delta.Yaw) + FMath::Square(Delta.Pitch));
		if (Angle < BestAngle && BharatGameplay::HasLineOfSight(GetWorld(), Eyes, Chest, GetOwner(), Other))
		{
			BestAngle = Angle;
			Best = Delta;
			BestDistM = FVector::Dist(Eyes, Chest) / 100.f;
		}
	}
	if (BestAngle >= ConeDeg)
	{
		return FRotator::ZeroRotator;
	}
	bharat::rules::FAimAssistInput Input;
	Input.YawErrorDeg = Best.Yaw;
	Input.PitchErrorDeg = Best.Pitch;
	Input.DistanceM = BestDistM;
	Input.Strength = Prefs->GetPrefs().AimAssistStrength;
	Input.ConeDeg = ConeDeg;
	Input.MaxDistanceM = MaxM;
	Input.PullDegPerS = FBharatTuning::Get(this, TEXT("combat.aim_assist_pull_deg_s"));
	Input.DeltaS = DeltaSeconds;
	const bharat::rules::FRecoilKick Pull = bharat::rules::AimAssistPull(Input);
	return FRotator(static_cast<float>(Pull.PitchDeg), static_cast<float>(Pull.YawDeg), 0.f);
}

bool UBharatCombatComponent::ShouldAutoFire() const
{
	const UBharatCombatPreferences* Prefs = GetPrefs(GetOwner());
	const FBharatFirearmRow* Row = BharatCombat::FindFirearm(this, EquippedWeapon);
	if (!Prefs || !Prefs->GetPrefs().bAutoFire || !Row || !bDrawn || AmmoInMagazine <= 0)
	{
		return false;
	}
	const FVector Eyes = BharatGameplay::EyeLocation(GetOwner());
	const FVector End = Eyes + GetAimDirection() * Row->EffectiveRangeM * 100.f;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BharatAutoFire), false, GetOwner());
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Eyes, End, BharatCollision::Bullet, Params))
	{
		return false;
	}
	const ABharatCharacter* Character = Cast<ABharatCharacter>(Hit.GetActor());
	const UBharatLawSubsystem* Law = GetWorld()->GetSubsystem<UBharatLawSubsystem>();
	// Never auto-fire at someone the rules protect; it would only produce rejected shots.
	return Character && !Character->IsDowned() && (!Law || Law->CanPlayerHarm(Cast<APawn>(GetOwner()), Character));
}

bool UBharatCombatComponent::FindCoverSnapPoint(FVector& OutPoint, FVector& OutNormal) const
{
	const UBharatCombatPreferences* Prefs = GetPrefs(GetOwner());
	if (!Prefs || !Prefs->GetPrefs().bCoverSnap)
	{
		return false;
	}
	const FVector Start = GetOwner()->GetActorLocation();
	const FVector End = Start + GetOwner()->GetActorForwardVector() * FBharatTuning::Get(this, TEXT("combat.cover_snap_cm"));
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BharatCoverSnap), false, GetOwner());
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params) && FMath::Abs(Hit.ImpactNormal.Z) < 0.3f)
	{
		OutPoint = Hit.ImpactPoint + Hit.ImpactNormal * 40.f;
		OutNormal = Hit.ImpactNormal;
		return true;
	}
	return false;
}

// ---------------------------------------------------------------- Debug

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatCombatGiveCommand(
	TEXT("Bharat.Combat.Give"),
	TEXT("Bharat.Combat.Give <weapon_id> [rounds]: gives every player the weapon and reserve ammo for this session (server, test builds)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 1)
		{
			return;
		}
		const FName Weapon(*Args[0]);
		const int32 Rounds = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 60;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			UBharatCombatComponent* Combat = UBharatCombatComponent::Get(It->Get() ? It->Get()->GetPawn() : nullptr);
			if (!Combat)
			{
				continue;
			}
			TArray<FName> Weapons = Combat->GetAvailableWeapons();
			Weapons.AddUnique(Weapon);
			TMap<FName, int32> Ammo;
			if (const FBharatFirearmRow* Row = BharatCombat::FindFirearm(World, Weapon))
			{
				Ammo.Add(FName(*Row->AmmoItem), Rounds);
			}
			Combat->SetInventory(Weapons, Ammo, Combat->IsArmourWorn());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBharatCombatTtkCommand(
	TEXT("Bharat.Combat.Ttk"),
	TEXT("Bharat.Combat.Ttk [distance_m]: prints shots and seconds to down for every firearm, with and without a vest."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UBharatContentSubsystem* Content = BharatGameplay::GetContent(World);
		if (!Content)
		{
			return;
		}
		const double Distance = Args.Num() > 0 ? FCString::Atod(*Args[0]) : 10.0;
		const FBharatCombatRulesRow& Rules = BharatCombat::GetCombatRules(World);
		for (const FBharatFirearmRow* Row : Content->GetAllRows<FBharatFirearmRow>(BharatCombatTables::Firearms))
		{
			const bharat::rules::FFirearmStats Stats = BharatCombat::ToStats(*Row);
			bharat::rules::FArmourState Vest{true, Rules.ArmourDurability};
			const bharat::rules::FTimeToDown Bare = bharat::rules::TimeToDown(Stats, Distance, bharat::rules::EBodyRegion::Torso, {}, BharatCombat::ToArmourRules(Rules), BharatCombat::ToMultipliers(Rules), Rules.HealthMax);
			const bharat::rules::FTimeToDown Armoured = bharat::rules::TimeToDown(Stats, Distance, bharat::rules::EBodyRegion::Torso, Vest, BharatCombat::ToArmourRules(Rules), BharatCombat::ToMultipliers(Rules), Rules.HealthMax);
			UE_LOG(LogBharatCombat, Display, TEXT("%s @%.0f m: %d shots %.2f s; vest %d shots %.2f s"), *Row->Id, Distance, Bare.Shots, Bare.Seconds, Armoured.Shots, Armoured.Seconds);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
