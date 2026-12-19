// Copyright DABDABA. All rights reserved.

#include "Combat/DabdabaCombatComponent.h"

#include "Character/DabdabaCharacter.h"
#include "Combat/DabdabaBallisticsSubsystem.h"
#include "Combat/DabdabaCombatPreferences.h"
#include "Core/DabdabaCollision.h"
#include "Core/DabdabaComponentInjection.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Core/DabdabaTypes.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Law/DabdabaEvidenceSubsystem.h"
#include "Law/DabdabaFactionComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawSubsystem.h"
#include "Law/DabdabaWantedComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "DabdabaCombat"

DABDABA_INJECT_COMPONENT(ADabdabaCharacter, UDabdabaCombatComponent, EDabdabaInjectWhere::Server);

namespace
{
	/** Fists are always available and need no inventory item. */
	const FName FistsId(TEXT("fists"));
	/** Police-issued reserve per issued firearm on duty: three magazines, refilled at each duty start. */
	constexpr int32 PoliceIssueMagazines = 3;

	using dabdaba::rules::EShotVerdict;
}

UDabdabaCombatComponent::UDabdabaCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

UDabdabaCombatComponent* UDabdabaCombatComponent::Get(const AActor* Actor)
{
	return Actor ? Actor->FindComponentByClass<UDabdabaCombatComponent>() : nullptr;
}

void UDabdabaCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// What others need to animate and judge you (a drawn weapon is visible); ammo and the wheel are the owner's.
	DOREPLIFETIME(UDabdabaCombatComponent, EquippedWeapon);
	DOREPLIFETIME(UDabdabaCombatComponent, bDrawn);
	DOREPLIFETIME(UDabdabaCombatComponent, bReloading);
	DOREPLIFETIME(UDabdabaCombatComponent, bAiming);
	DOREPLIFETIME(UDabdabaCombatComponent, bArmourWorn);
	DOREPLIFETIME_CONDITION(UDabdabaCombatComponent, AmmoInMagazine, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDabdabaCombatComponent, ReserveForEquipped, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDabdabaCombatComponent, OwnedWeapons, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UDabdabaCombatComponent, IssuedWeapons, COND_OwnerOnly);
}

void UDabdabaCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner()->HasAuthority())
	{
		RequestInventory();
	}
}

void UDabdabaCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReloadTimer);
		World->GetTimerManager().ClearTimer(InventoryRetry);
	}
	Super::EndPlay(EndPlayReason);
}

void UDabdabaCombatComponent::RequestInventory()
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(GetOwner());
	if (CharacterId.IsEmpty())
	{
		// A fresh body has no player yet (possession follows spawning). NPCs never get one, so stop asking after a while.
		if (bNpc || ++InventoryAttempts > 15)
		{
			return;
		}
		GetWorld()->GetTimerManager().SetTimer(InventoryRetry, FTimerDelegate::CreateUObject(this, &UDabdabaCombatComponent::RequestInventory), 2.f, false);
		return;
	}
	TWeakObjectPtr<UDabdabaCombatComponent> WeakThis(this);
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_inventory_list"), DabdabaGameplay::CharacterPayload(CharacterId), FDabdabaRpcComplete::CreateLambda([WeakThis](const FDabdabaRpcResult& Result)
	{
		UDabdabaCombatComponent* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		if (!Result.bOk || !Result.Payload.IsValid())
		{
			UE_LOG(LogDabdabaCombat, Warning, TEXT("srv_inventory_list failed (%s): no owned weapons this session"), *Result.Reason);
			return;
		}
		const FDabdabaCombatRulesRow& Rules = DabdabaCombat::GetCombatRules(Self);
		const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(Self);
		TSet<FName> AmmoItems;
		if (Content)
		{
			for (const FDabdabaFirearmRow* Row : Content->GetAllRows<FDabdabaFirearmRow>(DabdabaCombatTables::Firearms))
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
				if (DabdabaCombat::FindFirearm(Self, Id) || DabdabaCombat::FindMelee(Self, Id))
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

void UDabdabaCombatComponent::SetInventory(const TArray<FName>& Weapons, const TMap<FName, int32>& AmmoByItem, bool bHasVest)
{
	OwnedWeapons = Weapons;
	Reserve = AmmoByItem;
	bArmourWorn = bHasVest;
	if (bHasVest && Armour.Durability <= 0.0)
	{
		Armour.bWorn = true;
		Armour.Durability = DabdabaCombat::GetCombatRules(this).ArmourDurability;
	}
	Armour.bWorn = bHasVest;
	if (bDrawn && !IsWeaponAvailable(EquippedWeapon))
	{
		Holster();
	}
	RefreshReserve();
}

void UDabdabaCombatComponent::SetNpcArmed(const TArray<FName>& Weapons)
{
	bNpc = true;
	IssuedWeapons = Weapons;
	for (const FName& Weapon : Weapons)
	{
		if (const FDabdabaFirearmRow* Row = DabdabaCombat::FindFirearm(this, Weapon))
		{
			MagazineByWeapon.Add(Weapon, Row->Magazine);
		}
	}
}

bool UDabdabaCombatComponent::IsWeaponAvailable(FName WeaponId) const
{
	return WeaponId == FistsId || OwnedWeapons.Contains(WeaponId) || IssuedWeapons.Contains(WeaponId);
}

TArray<FName> UDabdabaCombatComponent::GetAvailableWeapons() const
{
	TArray<FName> Out = IssuedWeapons;
	for (const FName& Weapon : OwnedWeapons)
	{
		Out.AddUnique(Weapon);
	}
	return Out;
}

bool UDabdabaCombatComponent::HasFirearmDrawn() const
{
	return bDrawn && DabdabaCombat::FindFirearm(this, EquippedWeapon) != nullptr;
}

int32 UDabdabaCombatComponent::GetReserve(FName WeaponId, FName AmmoItem) const
{
	if (bNpc)
	{
		return TNumericLimits<int32>::Max() / 2;
	}
	// Armoury rounds only feed the issued weapon: they never mix with ammo the player bought.
	const int32* Found = IssuedWeapons.Contains(WeaponId) ? IssuedReserve.Find(WeaponId) : Reserve.Find(AmmoItem);
	return Found ? *Found : 0;
}

void UDabdabaCombatComponent::RefreshReserve()
{
	const FDabdabaFirearmRow* Row = DabdabaCombat::FindFirearm(this, EquippedWeapon);
	ReserveForEquipped = Row ? FMath::Min(GetReserve(EquippedWeapon, FName(*Row->AmmoItem)), 9999) : 0;
	AmmoInMagazine = Row ? MagazineByWeapon.FindRef(EquippedWeapon) : 0;
	OnAmmoChanged.Broadcast(AmmoInMagazine, ReserveForEquipped);
}

dabdaba::rules::ECarryVerdict UDabdabaCombatComponent::EvaluateCarryFor(FName WeaponId) const
{
	dabdaba::rules::FCarryFacts Facts;
	if (const FDabdabaFirearmRow* Row = DabdabaCombat::FindFirearm(this, WeaponId))
	{
		Facts.bCivilianLicensable = Row->bCivilianLicensable;
		Facts.bPoliceIssue = Row->bPoliceIssue;
		Facts.MinPoliceRank = Row->MinPoliceRank;
	}
	else if (const FDabdabaMeleeRow* Melee = DabdabaCombat::FindMelee(this, WeaponId))
	{
		// Melee needs no licence; police-only melee (the lathi) is only for police.
		if (!Melee->bPoliceIssue)
		{
			return dabdaba::rules::ECarryVerdict::Allowed;
		}
		Facts.bPoliceIssue = true;
	}
	else
	{
		return WeaponId == FistsId ? dabdaba::rules::ECarryVerdict::Allowed : dabdaba::rules::ECarryVerdict::Prohibited;
	}
	if (bNpc)
	{
		return dabdaba::rules::ECarryVerdict::Allowed;
	}
	if (const FDabdabaPlayerProfile* Profile = DabdabaGameplay::GetProfile(GetOwner()))
	{
		Facts.bHasWeaponLicence = Profile->bHasWeaponLicence;
	}
	if (const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(GetOwner()))
	{
		Facts.bIsPolice = Faction->GetFaction() == EDabdabaFaction::Police;
		Facts.bOnDuty = Faction->IsOnDuty();
		Facts.PoliceRank = Faction->GetRank();
	}
	return dabdaba::rules::EvaluateCarry(Facts);
}

void UDabdabaCombatComponent::FindIllegalWeapons(TArray<FName>& OutWeapons) const
{
	for (const FName& Weapon : OwnedWeapons)
	{
		if (dabdaba::rules::IsCarryCrime(EvaluateCarryFor(Weapon)))
		{
			OutWeapons.Add(Weapon);
		}
	}
}

void UDabdabaCombatComponent::ConfiscateWeapons(const TArray<FName>& Weapons)
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(GetOwner());
	for (const FName& Weapon : Weapons)
	{
		if (OwnedWeapons.Remove(Weapon) > 0 && !CharacterId.IsEmpty())
		{
			// Seized items leave the inventory through the ledger (the backend is the authority for items).
			TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(CharacterId);
			Payload->SetStringField(TEXT("item_id"), Weapon.ToString());
			Payload->SetNumberField(TEXT("quantity"), 1);
			DabdabaGameplay::CallServerRpc(this, TEXT("srv_item_consume"), Payload, FDabdabaRpcComplete::CreateLambda([Weapon](const FDabdabaRpcResult& Result)
			{
				UE_CLOG(!Result.bOk, LogDabdabaCombat, Warning, TEXT("Seizing %s failed: %s"), *Weapon.ToString(), *Result.Reason);
			}));
		}
		MagazineByWeapon.Remove(Weapon);
	}
	if (bDrawn && !IsWeaponAvailable(EquippedWeapon))
	{
		Holster();
	}
}

void UDabdabaCombatComponent::SetPoliceLoadout(bool bOnDuty, int32 Rank)
{
	IssuedWeapons.Reset();
	IssuedReserve.Reset();
	if (bOnDuty)
	{
		if (const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(this))
		{
			for (const FDabdabaFirearmRow* Row : Content->GetAllRows<FDabdabaFirearmRow>(DabdabaCombatTables::Firearms))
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
			for (const FDabdabaMeleeRow* Row : Content->GetAllRows<FDabdabaMeleeRow>(DabdabaCombatTables::Melee))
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

bool UDabdabaCombatComponent::AuthorityDraw(FName WeaponId)
{
	if (!CanFight() || !IsWeaponAvailable(WeaponId))
	{
		return false;
	}
	UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	const bool bFirearm = DabdabaCombat::FindFirearm(this, WeaponId) != nullptr;
	if (bFirearm && Law && Law->IsInSafeZone(GetOwner()->GetActorLocation()))
	{
		DabdabaGameplay::Notify(GetOwner(), TEXT("Police"), LOCTEXT("SafeZoneTitle", "Safe zone"), LOCTEXT("SafeZoneDraw", "Weapons stay holstered here."));
		return false;
	}
	const dabdaba::rules::ECarryVerdict Carry = EvaluateCarryFor(WeaponId);
	if (Carry == dabdaba::rules::ECarryVerdict::PoliceOnly && !bNpc)
	{
		// The carbine and the lathi stay in the armoury for anyone below the rank.
		const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(GetOwner());
		if (Faction && Faction->GetFaction() == EDabdabaFaction::Police)
		{
			DabdabaGameplay::Notify(GetOwner(), TEXT("Police"), LOCTEXT("RankTitle", "Armoury"), LOCTEXT("RankBody", "Your rank does not allow this weapon."));
			return false;
		}
	}
	EquippedWeapon = WeaponId;
	bDrawn = true;
	bReloading = false;
	DrawReadyTime = GetWorld()->GetTimeSeconds() + FDabdabaTuning::Get(this, TEXT("combat.holster_seconds"));
	Recoil = dabdaba::rules::FRecoilState();
	RefreshReserve();
	OnWeaponChanged.Broadcast(EquippedWeapon, bDrawn);

	// Drawing a weapon you may not carry in front of police is the unlicensed_weapon crime.
	if (dabdaba::rules::IsCarryCrime(Carry) && Law && !bNpc)
	{
		const FVector Eyes = DabdabaGameplay::EyeLocation(GetOwner());
		const float SightCm = FDabdabaTuning::Get(this, TEXT("law.police_sight_m")) * 100.f;
		if (UDabdabaWantedComponent::IsSeenByAny(GetWorld(), Eyes, GetOwner(), Law->GetAllPolicePawns(), SightCm))
		{
			Law->ReportCrime(Cast<APawn>(GetOwner()), TEXT("unlicensed_weapon"), GetOwner()->GetActorLocation());
		}
	}
	return true;
}

void UDabdabaCombatComponent::Holster()
{
	if (!bDrawn && !bReloading)
	{
		return;
	}
	if (DabdabaCombat::FindFirearm(this, EquippedWeapon))
	{
		MagazineByWeapon.Add(EquippedWeapon, AmmoInMagazine);
	}
	bDrawn = false;
	bReloading = false;
	bAiming = false;
	GetWorld()->GetTimerManager().ClearTimer(ReloadTimer);
	OnWeaponChanged.Broadcast(EquippedWeapon, bDrawn);
}

void UDabdabaCombatComponent::HolsterForSafeZone()
{
	if (HasFirearmDrawn())
	{
		Holster();
		DabdabaGameplay::Notify(GetOwner(), TEXT("Police"), LOCTEXT("SafeZoneTitle", "Safe zone"), LOCTEXT("SafeZoneHolster", "You put your weapon away. No weapons here."));
	}
}

bool UDabdabaCombatComponent::CanFight() const
{
	const ADabdabaCharacter* Body = Cast<ADabdabaCharacter>(GetOwner());
	return !bRestrained && !(Body && Body->IsDowned());
}

void UDabdabaCombatComponent::SetRestrained(bool bInRestrained)
{
	bRestrained = bInRestrained;
	if (bRestrained)
	{
		Holster();
	}
}

void UDabdabaCombatComponent::OnRep_Weapon()
{
	OnWeaponChanged.Broadcast(EquippedWeapon, bDrawn);
}

void UDabdabaCombatComponent::OnRep_Ammo()
{
	OnAmmoChanged.Broadcast(AmmoInMagazine, ReserveForEquipped);
}

FVector UDabdabaCombatComponent::GetAimDirection() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn ? Pawn->GetBaseAimRotation().Vector() : GetOwner()->GetActorForwardVector();
}

void UDabdabaCombatComponent::ReportRejected(EShotVerdict Verdict)
{
	ClientShotRejected(FName(dabdaba::rules::ShotVerdictName(Verdict)));
	// Ordinary misses of rate or ammo happen with lag; only geometry lies count towards the moderation flag.
	if (Verdict != EShotVerdict::AimDeviation && Verdict != EShotVerdict::MuzzleTooFar && Verdict != EShotVerdict::FireRate)
	{
		return;
	}
	const int32 Threshold = FMath::Max(1, FDabdabaTuning::GetInt(this, TEXT("combat.suspicious_shots_flag")));
	if (++RejectedShots % Threshold == 0)
	{
		const FString CharacterId = DabdabaGameplay::GetCharacterId(GetOwner());
		if (!CharacterId.IsEmpty())
		{
			TSharedRef<FJsonObject> Payload = DabdabaGameplay::CharacterPayload(CharacterId);
			Payload->SetStringField(TEXT("kind"), TEXT("hit_validation"));
			Payload->SetStringField(TEXT("ref"), FString::Printf(TEXT("%s x%d"), ANSI_TO_TCHAR(dabdaba::rules::ShotVerdictName(Verdict)), RejectedShots));
			DabdabaGameplay::CallServerRpc(this, TEXT("srv_heat_event"), Payload, FDabdabaRpcComplete());
		}
		UE_LOG(LogDabdabaCombat, Warning, TEXT("%s: %d rejected shots (last %hs)"), *GetNameSafe(GetOwner()), RejectedShots, dabdaba::rules::ShotVerdictName(Verdict));
	}
}

EShotVerdict UDabdabaCombatComponent::AuthorityFire(const FVector& MuzzleCm, const FVector& Direction, double ViewTimeS, bool bSkipClientChecks)
{
	const FDabdabaFirearmRow* Row = DabdabaCombat::FindFirearm(this, EquippedWeapon);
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
	const UDabdabaLawSubsystem* Law = World->GetSubsystem<UDabdabaLawSubsystem>();
	if (Law && Law->IsInSafeZone(GetOwner()->GetActorLocation()))
	{
		HolsterForSafeZone();
		return EShotVerdict::SafeZone;
	}
	const dabdaba::rules::FFirearmStats Stats = DabdabaCombat::ToStats(*Row);
	if (!dabdaba::rules::TryConsumeShot(FireRate, Stats.Rpm, Now, FDabdabaTuning::Get(this, TEXT("combat.fire_burst_capacity"))))
	{
		return EShotVerdict::FireRate;
	}
	// Recoil recovers between shots, so the allowance shrinks again when the player waits.
	if (Recoil.LastShotS >= 0.0)
	{
		dabdaba::rules::RecoverRecoil(Recoil, Stats, Now - Recoil.LastShotS);
	}
	if (!bSkipClientChecks)
	{
		const FVector Eyes = DabdabaGameplay::EyeLocation(GetOwner());
		if (FVector::Dist(MuzzleCm, Eyes) > FDabdabaTuning::Get(this, TEXT("combat.muzzle_tolerance_cm")) || !DabdabaGameplay::HasLineOfSight(World, Eyes, MuzzleCm, GetOwner(), nullptr))
		{
			// The second check stops a claimed muzzle on the far side of a thin wall.
			return EShotVerdict::MuzzleTooFar;
		}
		const double Allowed = dabdaba::rules::AllowedAimDeviationDeg(Stats, bAiming, Recoil, FDabdabaTuning::Get(this, TEXT("combat.aim_tolerance_deg")));
		if (dabdaba::rules::AngleBetweenDeg(DabdabaCombat::ToVec(Direction), DabdabaCombat::ToVec(GetAimDirection())) > Allowed)
		{
			return EShotVerdict::AimDeviation;
		}
	}

	--AmmoInMagazine;
	MagazineByWeapon.Add(EquippedWeapon, AmmoInMagazine);
	dabdaba::rules::ApplyShotRecoil(Recoil, Stats, Now, static_cast<uint32>(GetUniqueID()) ^ static_cast<uint32>(Recoil.ShotIndex * 2654435761u));

	const double ClampedView = dabdaba::rules::ClampRewindTime(Now, ViewTimeS);
	UDabdabaBallisticsSubsystem* Ballistics = World->GetSubsystem<UDabdabaBallisticsSubsystem>();
	const float SpreadDeg = static_cast<float>(bAiming ? Stats.SpreadAdsDeg : Stats.SpreadHipDeg);
	FRandomStream Stream(static_cast<int32>(GetUniqueID() * 31 + Recoil.ShotIndex));
	for (int32 Pellet = 0; Pellet < Stats.Pellets && Ballistics; ++Pellet)
	{
		// Pellet spread is rolled on the server; a single bullet follows the validated client direction.
		const FVector Dir = Stats.Pellets > 1 ? Stream.VRandCone(Direction, FMath::DegreesToRadians(SpreadDeg)) : Direction;
		Ballistics->Launch(Cast<APawn>(GetOwner()), EquippedWeapon, Stats, MuzzleCm, Dir, ClampedView);
	}
	if (UDabdabaEvidenceSubsystem* Evidence = World->GetSubsystem<UDabdabaEvidenceSubsystem>())
	{
		Evidence->RecordCasing(Cast<APawn>(GetOwner()), EquippedWeapon, GetOwner()->GetActorLocation());
	}
	OnAmmoChanged.Broadcast(AmmoInMagazine, ReserveForEquipped);
	return EShotVerdict::Accepted;
}

EShotVerdict UDabdabaCombatComponent::AuthorityFireAt(const FVector& TargetPoint, float InaccuracyDeg)
{
	const FVector Muzzle = DabdabaGameplay::EyeLocation(GetOwner());
	const FVector Dir = FMath::VRandCone((TargetPoint - Muzzle).GetSafeNormal(), FMath::DegreesToRadians(FMath::Max(0.f, InaccuracyDeg)));
	if (AmmoInMagazine <= 0 && !bReloading)
	{
		ServerReload_Implementation();
	}
	return AuthorityFire(Muzzle, Dir, GetWorld()->GetTimeSeconds(), true);
}

void UDabdabaCombatComponent::ApplyFirearmHit(APawn* Shooter, APawn* Target, FName WeaponId, const dabdaba::rules::FFirearmStats& Stats, double DistanceM,
	dabdaba::rules::EBodyRegion Region, bool bLeft, double DamageScale, const FVector& HitLocation)
{
	ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(Target);
	UWorld* World = Target ? Target->GetWorld() : nullptr;
	if (!Character || !World || Character->IsDowned())
	{
		return;
	}
	UDabdabaLawSubsystem* Law = World->GetSubsystem<UDabdabaLawSubsystem>();
	if (!Law || !Law->CanPlayerHarm(Shooter, Target))
	{
		return; // history policy, new-player protection or a safe zone: the bullet does nothing, not even to the vest
	}
	const FDabdabaCombatRulesRow& Rules = DabdabaCombat::GetCombatRules(Target);
	UDabdabaCombatComponent* TargetCombat = Get(Target);
	dabdaba::rules::FArmourState NoArmour;
	dabdaba::rules::FArmourState& ArmourState = TargetCombat ? TargetCombat->Armour : NoArmour;
	dabdaba::rules::FInjuryTuning Injury;
	Injury.LimbFractureDamageRef = FDabdabaTuning::Get(Target, TEXT("combat.limb_fracture_damage_ref"));
	const dabdaba::rules::FHitOutcome Outcome = dabdaba::rules::ResolveFirearmHit(Stats, DistanceM, Region, ArmourState,
		DabdabaCombat::ToArmourRules(Rules), DabdabaCombat::ToMultipliers(Rules), DamageScale, Injury);
	if (Outcome.bArmourInvolved)
	{
		dabdaba::rules::WearArmour(ArmourState, Outcome);
		if (TargetCombat && !ArmourState.Protects() && TargetCombat->bArmourWorn)
		{
			// A vest worn to zero is gone: the backend removes the item.
			TargetCombat->bArmourWorn = false;
			const FString TargetId = DabdabaGameplay::GetCharacterId(Target);
			if (!TargetId.IsEmpty())
			{
				TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(TargetId);
				Payload->SetStringField(TEXT("item_id"), Rules.ArmourItem);
				Payload->SetNumberField(TEXT("quantity"), 1);
				DabdabaGameplay::CallServerRpc(Target, TEXT("srv_item_consume"), Payload, FDabdabaRpcComplete());
			}
		}
	}

	FDabdabaDamageEvent Event;
	Event.BodyPart = DabdabaCombat::ToBodyPart(Region, bLeft);
	Event.Kind = Stats.Pellets > 1 ? EDabdabaDamageKind::Pellet : EDabdabaDamageKind::Bullet;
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
	if (UDabdabaWantedComponent* ShooterWanted = UDabdabaWantedComponent::Get(Shooter))
	{
		ShooterWanted->NoteAggression(Target);
	}
	// Crime: lawful police force against a wanted suspect is not a crime; everything else is.
	const UDabdabaFactionComponent* ShooterFaction = UDabdabaFactionComponent::Get(Shooter);
	const UDabdabaCombatComponent* ShooterCombat = Get(Shooter);
	const bool bShooterPolice = (ShooterFaction && ShooterFaction->IsPoliceOnDuty()) || (ShooterCombat && ShooterCombat->bNpc);
	const int32 TargetFir = Law->GetFirLevel(Target);
	if (bShooterPolice && TargetFir >= 2)
	{
		if (bDowned && DabdabaGameplay::IsPlayerPawn(Shooter) && DabdabaGameplay::IsPlayerPawn(Target))
		{
			Law->HandlePlayerDowned(Shooter, Target);
		}
		return;
	}
	const UDabdabaFactionComponent* TargetFaction = UDabdabaFactionComponent::Get(Target);
	const UDabdabaCombatComponent* TargetCombatConst = TargetCombat;
	const bool bTargetPolice = (TargetFaction && TargetFaction->IsPoliceOnDuty()) || (TargetCombatConst && TargetCombatConst->bNpc);
	FName Crime = bTargetPolice ? FName(TEXT("shooting_police")) : FName(TEXT("shooting_civilian"));
	if (bDowned && !bTargetPolice)
	{
		Crime = TEXT("murder");
	}
	if (DabdabaGameplay::IsPlayerPawn(Shooter))
	{
		Law->ReportCrime(Shooter, Crime, HitLocation, Target);
	}
	if (bDowned && DabdabaGameplay::IsPlayerPawn(Shooter) && DabdabaGameplay::IsPlayerPawn(Target))
	{
		Law->HandlePlayerDowned(Shooter, Target);
	}
}

bool UDabdabaCombatComponent::AuthorityMelee(APawn* Target)
{
	const FName WeaponId = bDrawn && DabdabaCombat::FindMelee(this, EquippedWeapon) ? EquippedWeapon : FistsId;
	const FDabdabaMeleeRow* Row = DabdabaCombat::FindMelee(this, WeaponId);
	ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(Target);
	UWorld* World = GetWorld();
	const double Now = World->GetTimeSeconds();
	if (!Row || !Character || Target == GetOwner() || !CanFight() || Character->IsDowned() || Now - LastMeleeTime < Row->CooldownS)
	{
		return false;
	}
	const float Distance = FVector::Dist(GetOwner()->GetActorLocation(), Target->GetActorLocation());
	if (!dabdaba::rules::IsMeleeInReach(Row->RangeCm, Distance, FDabdabaTuning::Get(this, TEXT("combat.melee_tolerance_cm"))))
	{
		return false;
	}
	if (!DabdabaGameplay::HasLineOfSight(World, DabdabaGameplay::EyeLocation(GetOwner()), DabdabaGameplay::EyeLocation(Target), GetOwner(), Target))
	{
		return false;
	}
	UDabdabaLawSubsystem* Law = World->GetSubsystem<UDabdabaLawSubsystem>();
	if (!Law || !Law->CanPlayerHarm(Cast<APawn>(GetOwner()), Target))
	{
		return false;
	}
	LastMeleeTime = Now;
	const FDabdabaCombatRulesRow& Rules = DabdabaCombat::GetCombatRules(this);
	const dabdaba::rules::FHitOutcome Outcome = dabdaba::rules::ResolveMeleeHit(Row->Damage, dabdaba::rules::EBodyRegion::Torso,
		DabdabaCombat::ToMultipliers(Rules), Row->BleedChancePercent, Row->FractureChancePercent);
	FDabdabaDamageEvent Event;
	Event.BodyPart = EDabdabaBodyPart::Torso;
	Event.Kind = EDabdabaDamageKind::Melee;
	Event.Damage = static_cast<float>(Outcome.Damage);
	Event.BleedChance = static_cast<float>(Outcome.BleedChance);
	Event.FractureChance = static_cast<float>(Outcome.FractureChance);
	Event.Instigator = GetOwner();
	Event.SourceId = WeaponId;
	Event.HitLocation = Target->GetActorLocation();
	Law->DealDamage(Cast<APawn>(GetOwner()), Character, Event);

	if (UDabdabaWantedComponent* Wanted = UDabdabaWantedComponent::Get(GetOwner()))
	{
		Wanted->NoteAggression(Target);
	}
	const UDabdabaFactionComponent* Faction = UDabdabaFactionComponent::Get(GetOwner());
	const bool bLawful = (bNpc || (Faction && Faction->IsPoliceOnDuty())) && Law->GetFirLevel(Target) >= 1;
	if (!bLawful && DabdabaGameplay::IsPlayerPawn(GetOwner()))
	{
		Law->ReportCrime(Cast<APawn>(GetOwner()), Character->IsDowned() ? FName(TEXT("murder")) : FName(TEXT("assault")), Target->GetActorLocation(), Target);
	}
	if (Character->IsDowned() && DabdabaGameplay::IsPlayerPawn(GetOwner()) && DabdabaGameplay::IsPlayerPawn(Target))
	{
		Law->HandlePlayerDowned(Cast<APawn>(GetOwner()), Target);
	}
	return true;
}

void UDabdabaCombatComponent::FinishReload()
{
	const FDabdabaFirearmRow* Row = DabdabaCombat::FindFirearm(this, EquippedWeapon);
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
		const FString CharacterId = DabdabaGameplay::GetCharacterId(GetOwner());
		TSharedRef<FJsonObject> Payload = DabdabaGameplay::KeyedPayload(CharacterId);
		Payload->SetStringField(TEXT("item_id"), Row->AmmoItem);
		Payload->SetNumberField(TEXT("quantity"), Rounds);
		TWeakObjectPtr<UDabdabaCombatComponent> WeakThis(this);
		const FName Weapon = EquippedWeapon;
		DabdabaGameplay::CallServerRpc(this, TEXT("srv_item_consume"), Payload, FDabdabaRpcComplete::CreateLambda([WeakThis, Weapon, Rounds](const FDabdabaRpcResult& Result)
		{
			UDabdabaCombatComponent* Self = WeakThis.Get();
			if (!Self || Result.bOk)
			{
				return;
			}
			// The ledger refused (no such ammo): take the rounds back out so ammo stays backend-authoritative.
			UE_LOG(LogDabdabaCombat, Warning, TEXT("srv_item_consume for ammo failed (%s); unloading %d rounds"), *Result.Reason, Rounds);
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

bool UDabdabaCombatComponent::ServerDraw_Validate(FName) { return true; }
void UDabdabaCombatComponent::ServerDraw_Implementation(FName WeaponId)
{
	if (bDrawn && EquippedWeapon != WeaponId)
	{
		Holster();
	}
	AuthorityDraw(WeaponId);
}

bool UDabdabaCombatComponent::ServerHolster_Validate() { return true; }
void UDabdabaCombatComponent::ServerHolster_Implementation()
{
	Holster();
}

bool UDabdabaCombatComponent::ServerSetAiming_Validate(bool) { return true; }
void UDabdabaCombatComponent::ServerSetAiming_Implementation(bool bInAiming)
{
	bAiming = bInAiming && bDrawn;
}

bool UDabdabaCombatComponent::ServerReload_Validate() { return true; }
void UDabdabaCombatComponent::ServerReload_Implementation()
{
	const FDabdabaFirearmRow* Row = DabdabaCombat::FindFirearm(this, EquippedWeapon);
	if (!Row || !bDrawn || bReloading || AmmoInMagazine >= Row->Magazine || GetReserve(EquippedWeapon, FName(*Row->AmmoItem)) <= 0)
	{
		return;
	}
	bReloading = true;
	const float Seconds = Row->bReloadPerRound ? Row->ReloadS / FMath::Max(1, Row->Magazine) : Row->ReloadS;
	GetWorld()->GetTimerManager().SetTimer(ReloadTimer, FTimerDelegate::CreateUObject(this, &UDabdabaCombatComponent::FinishReload), FMath::Max(0.05f, Seconds), false);
}

bool UDabdabaCombatComponent::ServerFire_Validate(FVector_NetQuantize, FVector_NetQuantizeNormal Direction, double ClientViewTime)
{
	return FMath::IsFinite(ClientViewTime) && !Direction.ContainsNaN();
}

void UDabdabaCombatComponent::ServerFire_Implementation(FVector_NetQuantize MuzzleCm, FVector_NetQuantizeNormal Direction, double ClientViewTime)
{
	const EShotVerdict Verdict = AuthorityFire(MuzzleCm, Direction.GetSafeNormal(), ClientViewTime, false);
	if (Verdict != EShotVerdict::Accepted)
	{
		ReportRejected(Verdict);
	}
}

bool UDabdabaCombatComponent::ServerMelee_Validate(APawn*) { return true; }
void UDabdabaCombatComponent::ServerMelee_Implementation(APawn* Target)
{
	AuthorityMelee(Target);
}

void UDabdabaCombatComponent::ClientShotRejected_Implementation(FName Verdict)
{
	OnShotRejected.Broadcast(Verdict);
}

bool UDabdabaCombatComponent::ServerRefreshInventory_Validate() { return true; }
void UDabdabaCombatComponent::ServerRefreshInventory_Implementation()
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
		GetWorld()->GetTimerManager().SetTimer(InventoryRetry, FTimerDelegate::CreateUObject(this, &UDabdabaCombatComponent::RequestInventory), 3.f, false);
	}
}

bool UDabdabaCombatComponent::PullTrigger()
{
	APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	const FDabdabaFirearmRow* Row = DabdabaCombat::FindFirearm(this, EquippedWeapon);
	if (!Controller || !Controller->IsLocalController() || !Row || !bDrawn || bReloading || AmmoInMagazine <= 0)
	{
		return false;
	}
	const dabdaba::rules::FFirearmStats Stats = DabdabaCombat::ToStats(*Row);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LocalRecoil.LastShotS < dabdaba::rules::ShotIntervalS(Stats) && LocalRecoil.LastShotS >= 0.0)
	{
		return false;
	}
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	const double ViewTime = GameState ? GameState->GetServerWorldTimeSeconds() : Now;
	const FVector Muzzle = DabdabaGameplay::EyeLocation(Pawn);
	const float SpreadDeg = static_cast<float>(bAiming ? Stats.SpreadAdsDeg : Stats.SpreadHipDeg);
	// Pellet weapons get their cone on the server, so only single bullets are scattered here.
	const FVector Direction = Stats.Pellets > 1 ? GetAimDirection() : FMath::VRandCone(GetAimDirection(), FMath::DegreesToRadians(SpreadDeg));
	ServerFire(Muzzle, Direction, ViewTime);

	// The kick turns the camera; the control rotation replicates, so the server's aim check moves with it.
	if (LocalRecoil.LastShotS >= 0.0)
	{
		dabdaba::rules::RecoverRecoil(LocalRecoil, Stats, Now - LocalRecoil.LastShotS);
	}
	const dabdaba::rules::FRecoilKick Kick = dabdaba::rules::RecoilKickForShot(Stats, LocalRecoil.ShotIndex, static_cast<uint32>(GetUniqueID()));
	dabdaba::rules::ApplyShotRecoil(LocalRecoil, Stats, Now, static_cast<uint32>(GetUniqueID()));
	Controller->SetControlRotation(Controller->GetControlRotation() + FRotator(Kick.PitchDeg, Kick.YawDeg, 0.0));
	return true;
}

// ---------------------------------------------------------------- Touch helpers (owning client)

namespace
{
	const UDabdabaCombatPreferences* GetPrefs(const AActor* Owner)
	{
		const APawn* Pawn = Cast<APawn>(Owner);
		const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
		const ULocalPlayer* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
		return LocalPlayer ? LocalPlayer->GetSubsystem<UDabdabaCombatPreferences>() : nullptr;
	}
}

FRotator UDabdabaCombatComponent::ComputeAimAssist(float DeltaSeconds) const
{
	const UDabdabaCombatPreferences* Prefs = GetPrefs(GetOwner());
	if (!Prefs || Prefs->GetPrefs().AimAssistStrength <= 0.f || !HasFirearmDrawn())
	{
		return FRotator::ZeroRotator;
	}
	const FVector Eyes = DabdabaGameplay::EyeLocation(GetOwner());
	const FRotator Aim = Cast<APawn>(GetOwner())->GetBaseAimRotation();
	const float MaxM = FDabdabaTuning::Get(this, TEXT("combat.aim_assist_max_m"));
	const float ConeDeg = FDabdabaTuning::Get(this, TEXT("combat.aim_assist_cone_deg"));
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaAimAssist), false, GetOwner());
	GetWorld()->OverlapMultiByObjectType(Overlaps, Eyes, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(MaxM * 100.f), Params);
	float BestAngle = ConeDeg;
	FRotator Best = FRotator::ZeroRotator;
	float BestDistM = 0.f;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const APawn* Other = Cast<APawn>(Overlap.GetActor());
		const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(Other);
		if (!Character || Character->IsDowned())
		{
			continue;
		}
		const FVector Chest = Other->GetActorLocation() + FVector(0, 0, 30.f);
		const FRotator To = (Chest - Eyes).Rotation();
		const FRotator Delta = (To - Aim).GetNormalized();
		const float Angle = FMath::Sqrt(FMath::Square(Delta.Yaw) + FMath::Square(Delta.Pitch));
		if (Angle < BestAngle && DabdabaGameplay::HasLineOfSight(GetWorld(), Eyes, Chest, GetOwner(), Other))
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
	dabdaba::rules::FAimAssistInput Input;
	Input.YawErrorDeg = Best.Yaw;
	Input.PitchErrorDeg = Best.Pitch;
	Input.DistanceM = BestDistM;
	Input.Strength = Prefs->GetPrefs().AimAssistStrength;
	Input.ConeDeg = ConeDeg;
	Input.MaxDistanceM = MaxM;
	Input.PullDegPerS = FDabdabaTuning::Get(this, TEXT("combat.aim_assist_pull_deg_s"));
	Input.DeltaS = DeltaSeconds;
	const dabdaba::rules::FRecoilKick Pull = dabdaba::rules::AimAssistPull(Input);
	return FRotator(static_cast<float>(Pull.PitchDeg), static_cast<float>(Pull.YawDeg), 0.f);
}

bool UDabdabaCombatComponent::ShouldAutoFire() const
{
	const UDabdabaCombatPreferences* Prefs = GetPrefs(GetOwner());
	const FDabdabaFirearmRow* Row = DabdabaCombat::FindFirearm(this, EquippedWeapon);
	if (!Prefs || !Prefs->GetPrefs().bAutoFire || !Row || !bDrawn || AmmoInMagazine <= 0)
	{
		return false;
	}
	const FVector Eyes = DabdabaGameplay::EyeLocation(GetOwner());
	const FVector End = Eyes + GetAimDirection() * Row->EffectiveRangeM * 100.f;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaAutoFire), false, GetOwner());
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Eyes, End, DabdabaCollision::Bullet, Params))
	{
		return false;
	}
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(Hit.GetActor());
	const UDabdabaLawSubsystem* Law = GetWorld()->GetSubsystem<UDabdabaLawSubsystem>();
	// Never auto-fire at someone the rules protect; it would only produce rejected shots.
	return Character && !Character->IsDowned() && (!Law || Law->CanPlayerHarm(Cast<APawn>(GetOwner()), Character));
}

bool UDabdabaCombatComponent::FindCoverSnapPoint(FVector& OutPoint, FVector& OutNormal) const
{
	const UDabdabaCombatPreferences* Prefs = GetPrefs(GetOwner());
	if (!Prefs || !Prefs->GetPrefs().bCoverSnap)
	{
		return false;
	}
	const FVector Start = GetOwner()->GetActorLocation();
	const FVector End = Start + GetOwner()->GetActorForwardVector() * FDabdabaTuning::Get(this, TEXT("combat.cover_snap_cm"));
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaCoverSnap), false, GetOwner());
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params) && FMath::Abs(Hit.ImpactNormal.Z) < 0.3f)
	{
		OutPoint = Hit.ImpactPoint + Hit.ImpactNormal * 40.f;
		OutNormal = Hit.ImpactNormal;
		return true;
	}
	return false;
}

// ---------------------------------------------------------------- Debug

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaCombatGiveCommand(
	TEXT("Dabdaba.Combat.Give"),
	TEXT("Dabdaba.Combat.Give <weapon_id> [rounds]: gives every player the weapon and reserve ammo for this session (server, test builds)."),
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
			UDabdabaCombatComponent* Combat = UDabdabaCombatComponent::Get(It->Get() ? It->Get()->GetPawn() : nullptr);
			if (!Combat)
			{
				continue;
			}
			TArray<FName> Weapons = Combat->GetAvailableWeapons();
			Weapons.AddUnique(Weapon);
			TMap<FName, int32> Ammo;
			if (const FDabdabaFirearmRow* Row = DabdabaCombat::FindFirearm(World, Weapon))
			{
				Ammo.Add(FName(*Row->AmmoItem), Rounds);
			}
			Combat->SetInventory(Weapons, Ammo, Combat->IsArmourWorn());
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GDabdabaCombatTtkCommand(
	TEXT("Dabdaba.Combat.Ttk"),
	TEXT("Dabdaba.Combat.Ttk [distance_m]: prints shots and seconds to down for every firearm, with and without a vest."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(World);
		if (!Content)
		{
			return;
		}
		const double Distance = Args.Num() > 0 ? FCString::Atod(*Args[0]) : 10.0;
		const FDabdabaCombatRulesRow& Rules = DabdabaCombat::GetCombatRules(World);
		for (const FDabdabaFirearmRow* Row : Content->GetAllRows<FDabdabaFirearmRow>(DabdabaCombatTables::Firearms))
		{
			const dabdaba::rules::FFirearmStats Stats = DabdabaCombat::ToStats(*Row);
			dabdaba::rules::FArmourState Vest{true, Rules.ArmourDurability};
			const dabdaba::rules::FTimeToDown Bare = dabdaba::rules::TimeToDown(Stats, Distance, dabdaba::rules::EBodyRegion::Torso, {}, DabdabaCombat::ToArmourRules(Rules), DabdabaCombat::ToMultipliers(Rules), Rules.HealthMax);
			const dabdaba::rules::FTimeToDown Armoured = dabdaba::rules::TimeToDown(Stats, Distance, dabdaba::rules::EBodyRegion::Torso, Vest, DabdabaCombat::ToArmourRules(Rules), DabdabaCombat::ToMultipliers(Rules), Rules.HealthMax);
			UE_LOG(LogDabdabaCombat, Display, TEXT("%s @%.0f m: %d shots %.2f s; vest %d shots %.2f s"), *Row->Id, Distance, Bare.Shots, Bare.Seconds, Armoured.Shots, Armoured.Seconds);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
