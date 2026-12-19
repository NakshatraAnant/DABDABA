// Copyright DABDABA. All rights reserved.
//
// Types shared by several systems. A type used by one system only belongs in that system's folder.

#pragma once

#include "CoreMinimal.h"

#include "DabdabaTypes.generated.h"

/** The two currencies (docs/01_Game_design.md). Bank is a separate Cash account that cannot be robbed. */
UENUM(BlueprintType)
enum class EDabdabaCurrency : uint8
{
	Cash,
	Bank,
	Gold
};

/** Body parts that take damage independently (docs/01_Game_design.md, "Injuries"). */
UENUM(BlueprintType)
enum class EDabdabaBodyPart : uint8
{
	Head,
	Torso,
	LeftArm,
	RightArm,
	LeftLeg,
	RightLeg
};

UENUM(BlueprintType)
enum class EDabdabaVehicleClass : uint8
{
	TwoWheeler,
	ThreeWheeler,
	Car,
	Service
};

/** Licence classes (DECISIONS.md D-022). */
UENUM(BlueprintType)
enum class EDabdabaLicenceClass : uint8
{
	None,
	Mcwog UMETA(DisplayName = "Scooter (MCWOG)"),
	Mcwg UMETA(DisplayName = "Geared motorcycle (MCWG)"),
	Auto UMETA(DisplayName = "Auto-rickshaw badge"),
	Lmv UMETA(DisplayName = "Car (LMV)")
};

/** Version 1 factions plus the ones scheduled for later seasons (docs/01_Game_design.md, "Factions"). */
UENUM(BlueprintType)
enum class EDabdabaFaction : uint8
{
	None,
	Police,
	BichhooCompany,
	LaalTopi,
	SonaSyndicate,
	Medics,
	CityHall,
	Media
};

/** Zones of the Mumbai launch slice (docs/03_World_and_story.md). */
UENUM(BlueprintType)
enum class EDabdabaZone : uint8
{
	None,
	TerminusSquare,
	BazaarLanes,
	ChawlBlocks,
	SeaFace,
	HarbourDocks,
	BusinessStrip
};

/** Graphics tiers (docs/02_Technical_design.md). */
UENUM(BlueprintType)
enum class EDabdabaGraphicsTier : uint8
{
	Standard,
	High,
	Ultra
};

/** History dataset playability (docs/05_History_and_heritage.md). */
UENUM(BlueprintType)
enum class EDabdabaPlayability : uint8
{
	PlayableMission,
	WitnessMission,
	LoreOnly,
	VisitAndLore,
	ExplorationMission
};

UENUM(BlueprintType)
enum class EDabdabaSensitivity : uint8
{
	Low,
	Medium,
	High
};

/** Wallet snapshot as last reported by the backend. The client only displays it. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaWallet
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Economy")
	int64 Cash = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Economy")
	int64 Bank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Economy")
	int64 Gold = 0;
};

/**
 * What the backend tells the dedicated server (and the owning client) about a player when they join.
 * Filled from `srv_session_validate` (docs/dev/CONTRACTS.md section 4).
 */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaPlayerProfile
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	FString UserId;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	FString CharacterId;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	FString CharacterName;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	int32 Level = 1;

	/** The backend has verified this player as 18+ (DECISIONS.md D-807). Gates proximity voice. */
	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	bool bVoiceEligible = false;

	/** Unix seconds until which the "New in town" protection applies. */
	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	int64 NewPlayerUntilUnix = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	bool bTextMuted = false;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	bool bVoiceShadowMuted = false;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	EDabdabaFaction Faction = EDabdabaFaction::None;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	int32 FactionRank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	bool bIsModerator = false;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	TArray<EDabdabaLicenceClass> Licences;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	bool bHasWeaponLicence = false;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	bool bLicenceSuspended = false;

	/** Heritage sites where this player passed the mission and quiz, so may guide others. */
	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	TArray<FName> GuidePlaces;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	int32 CivicReputation = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Profile")
	int32 StreetReputation = 0;

	bool IsNewPlayerProtected(int64 NowUnix) const { return NowUnix < NewPlayerUntilUnix; }
};

/** What caused damage. Decides injuries (bleeding, fractures) and evidence (casings only for firearms). */
UENUM(BlueprintType)
enum class EDabdabaDamageKind : uint8
{
	Bullet,
	Pellet,
	Melee,
	Crash,
	Fall,
	Bleeding,
	Environment
};

/**
 * One server-side hit on a body part. Produced by Combat (validated hits), Vehicles (crashes) and the world (falls),
 * consumed by ADabdabaCharacter::ApplyBodyDamage on the server only. Clients never construct these.
 */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaDamageEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Damage")
	EDabdabaBodyPart BodyPart = EDabdabaBodyPart::Torso;

	UPROPERTY(BlueprintReadOnly, Category = "Damage")
	EDabdabaDamageKind Kind = EDabdabaDamageKind::Bullet;

	/** Health points after body-part multipliers and armour, already decided by the rules. */
	UPROPERTY(BlueprintReadOnly, Category = "Damage")
	float Damage = 0.f;

	/** Probability 0..1 that this hit starts bleeding / breaks a bone; rolled by the injury component. */
	UPROPERTY(BlueprintReadOnly, Category = "Damage")
	float BleedChance = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Damage")
	float FractureChance = 0.f;

	/** True when armour stopped the projectile (blunt damage only, no bleeding). */
	UPROPERTY(BlueprintReadOnly, Category = "Damage")
	bool bStoppedByArmour = false;

	/** Who caused it (a pawn, a vehicle or null for the environment). Used for FIRs and evidence. */
	UPROPERTY(BlueprintReadOnly, Category = "Damage")
	TWeakObjectPtr<AActor> Instigator;

	/** Weapon or vehicle row id from the content tables, for evidence and the kill feed of the moderation log. */
	UPROPERTY(BlueprintReadOnly, Category = "Damage")
	FName SourceId;

	UPROPERTY(BlueprintReadOnly, Category = "Damage")
	FVector_NetQuantize HitLocation = FVector::ZeroVector;
};
