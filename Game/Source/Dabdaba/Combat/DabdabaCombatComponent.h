// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Combat/DabdabaCombatTypes.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"

#include "DabdabaCombatComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaWeaponChanged, FName, WeaponId, bool, bDrawn);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaAmmoChanged, int32, InMagazine, int32, Reserve);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaShotRejected, FName, Verdict);

/**
 * Weapons of one character (docs/01_Game_design.md "Combat"; docs/02_Technical_design.md "hit validation").
 * The client asks to draw, aim, fire, reload and swing; the server checks licence, safe zones, fire rate, ammo, muzzle
 * position, aim deviation against spread and recoil, then simulates the bullet (UDabdabaBallisticsSubsystem) and applies
 * damage through ADabdabaCharacter::ApplyBodyDamage. Weapons and ammo come from the backend inventory; police-issue
 * weapons come with duty. The client never decides a hit, damage or ammo.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaCombatComponent();

	static UDabdabaCombatComponent* Get(const AActor* Actor);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ---- State for HUD and animation

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Combat") FName GetEquippedWeapon() const { return EquippedWeapon; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Combat") bool IsDrawn() const { return bDrawn; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Combat") bool IsReloading() const { return bReloading; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Combat") int32 GetAmmoInMagazine() const { return AmmoInMagazine; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Combat") int32 GetReserveAmmo() const { return ReserveForEquipped; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Combat") bool IsArmourWorn() const { return bArmourWorn; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Combat") bool HasFirearmDrawn() const;
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Combat") TArray<FName> GetAvailableWeapons() const;

	// ---- Requests from the owning client

	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Combat") void ServerDraw(FName WeaponId);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Combat") void ServerHolster();
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Combat") void ServerSetAiming(bool bInAiming);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Combat") void ServerReload();
	/** One trigger pull. ClientViewTime is the server time the client was showing (GameState server clock). */
	UFUNCTION(Server, Reliable, WithValidation) void ServerFire(FVector_NetQuantize MuzzleCm, FVector_NetQuantizeNormal Direction, double ClientViewTime);
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Combat") void ServerMelee(APawn* Target);

	/** Reads weapons, ammo and vest from the backend again, for example after a purchase. */
	UFUNCTION(Server, Reliable, WithValidation, BlueprintCallable, Category = "Dabdaba|Combat") void ServerRefreshInventory();

	/** The fire button, every frame it is held: local fire rate, spread and camera kick, then ServerFire. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Combat") bool PullTrigger();

	UFUNCTION(Client, Unreliable) void ClientShotRejected(FName Verdict);

	// ---- Server logic (also used by NPC police and other systems)

	/** Validates and fires one shot; returns the verdict. NPCs pass bSkipClientChecks. */
	dabdaba::rules::EShotVerdict AuthorityFire(const FVector& MuzzleCm, const FVector& Direction, double ViewTimeS, bool bSkipClientChecks);
	/** NPC: fire at a world point with NPC inaccuracy. */
	dabdaba::rules::EShotVerdict AuthorityFireAt(const FVector& TargetPoint, float InaccuracyDeg);
	bool AuthorityMelee(APawn* Target);
	bool AuthorityDraw(FName WeaponId);
	void Holster();
	/** Entering a safe zone: holster and tell the player why. */
	void HolsterForSafeZone();
	/** Cuffed characters cannot use weapons. */
	void SetRestrained(bool bInRestrained);
	/** Police duty: issue or take back police weapons (rank-gated: the carbine needs rank 3). */
	void SetPoliceLoadout(bool bOnDuty, int32 Rank);
	/** Weapons the character may not carry (no licence, police-only). */
	void FindIllegalWeapons(TArray<FName>& OutWeapons) const;
	/** Seizes weapons (frisk): removes them here and from the backend inventory. */
	void ConfiscateWeapons(const TArray<FName>& Weapons);
	/** Sets what the backend inventory holds (inventory response, tests, debug). */
	void SetInventory(const TArray<FName>& Weapons, const TMap<FName, int32>& AmmoByItem, bool bHasVest);
	/** NPC police: unlimited reserve, no backend consumption. */
	void SetNpcArmed(const TArray<FName>& Weapons);

	/** Whether this character may carry this weapon now. */
	dabdaba::rules::ECarryVerdict EvaluateCarryFor(FName WeaponId) const;

	/**
	 * Applies a resolved bullet hit to a target: protection checks, armour, damage event, crime and downing.
	 * Static so a bullet still lands after its shooter disconnects.
	 */
	static void ApplyFirearmHit(APawn* Shooter, APawn* Target, FName WeaponId, const dabdaba::rules::FFirearmStats& Stats, double DistanceM,
		dabdaba::rules::EBodyRegion Region, bool bLeft, double DamageScale, const FVector& HitLocation);

	// ---- Client helpers for touch controls (preferences in UDabdabaCombatPreferences)

	/** Aim-assist rotation to add this frame (yaw, pitch in degrees). Zero when off or no target. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Combat") FRotator ComputeAimAssist(float DeltaSeconds) const;
	/** Auto-fire: true when the crosshair rests on a pawn the player could legally shoot. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Combat") bool ShouldAutoFire() const;
	/** Cover snap: the nearest wall point in front within combat.cover_snap_cm. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Combat") bool FindCoverSnapPoint(FVector& OutPoint, FVector& OutNormal) const;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Combat") FDabdabaWeaponChanged OnWeaponChanged;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Combat") FDabdabaAmmoChanged OnAmmoChanged;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Combat") FDabdabaShotRejected OnShotRejected;

	/** Armour durability (server). */
	double GetArmourDurability() const { return Armour.Durability; }

protected:
	UFUNCTION() void OnRep_Weapon();
	UFUNCTION() void OnRep_Ammo();

	void FinishReload();
	void RefreshReserve();
	void RequestInventory();
	void ReportRejected(dabdaba::rules::EShotVerdict Verdict);
	int32 GetReserve(FName WeaponId, FName AmmoItem) const;
	bool IsWeaponAvailable(FName WeaponId) const;
	FVector GetAimDirection() const;

	UPROPERTY(ReplicatedUsing = OnRep_Weapon, BlueprintReadOnly, Category = "Dabdaba|Combat") FName EquippedWeapon;
	UPROPERTY(ReplicatedUsing = OnRep_Weapon, BlueprintReadOnly, Category = "Dabdaba|Combat") bool bDrawn = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Combat") bool bReloading = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Combat") bool bAiming = false;
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Dabdaba|Combat") bool bArmourWorn = false;
	UPROPERTY(ReplicatedUsing = OnRep_Ammo) int32 AmmoInMagazine = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Ammo) int32 ReserveForEquipped = 0;
	/** Owned and issued weapons, replicated to the owner for the weapon wheel. */
	UPROPERTY(Replicated) TArray<FName> OwnedWeapons;
	UPROPERTY(Replicated) TArray<FName> IssuedWeapons;

private:
	/** Bought ammo by ammo item, and armoury ammo by issued weapon. */
	TMap<FName, int32> Reserve;
	TMap<FName, int32> IssuedReserve;
	TMap<FName, int32> MagazineByWeapon;
	dabdaba::rules::FFireRateValidator FireRate;
	dabdaba::rules::FRecoilState Recoil;
	/** Owning client's own copy, for the camera kick only. */
	dabdaba::rules::FRecoilState LocalRecoil;
	dabdaba::rules::FArmourState Armour;
	double DrawReadyTime = 0.0;
	double LastMeleeTime = -100.0;
	double LastInventoryRequest = -100.0;
	int32 RejectedShots = 0;
	int32 InventoryAttempts = 0;
	bool bRestrained = false;

	/** False while cuffed or downed. */
	bool CanFight() const;
	bool bNpc = false;
	FTimerHandle ReloadTimer;
	FTimerHandle InventoryRetry;
};
