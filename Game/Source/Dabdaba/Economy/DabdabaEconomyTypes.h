// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DabdabaTypes.h"
#include "Engine/DataTable.h"

#include "DabdabaEconomyTypes.generated.h"

class UDabdabaContentSubsystem;

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaEconomy, Log, All);

namespace DabdabaEconomyTables
{
	inline const FName Prices(TEXT("Prices"));
	inline const FName Shops(TEXT("Shops"));
	inline const FName Vehicles(TEXT("Vehicles"));
	/** Single-row table built from the root of economy.json (Shared-file request in docs/manual/WS-F.md). */
	inline const FName EconomyRules(TEXT("EconomyRules"));
}

/** prices.json "items". Fixed-price items use Price; metered goods (fuel) use PricePerUnit. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaPriceRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString Category;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 Price = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") float PricePerUnit = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString Unit;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 EffectsHunger = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 EffectsThirst = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 EffectsEnergy = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 EffectsHygiene = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 ValidGameDays = 0;
	/** Gate such as "weapon_licence". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString Requires;
	/** Rounds in an ammo box. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 Units = 0;
	/** Vendor stock: what one stock item turns into at the cart. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString YieldsItem;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 YieldsUnits = 0;

	bool IsMetered() const { return Price <= 0 && PricePerUnit > 0.f; }
};

/** shops.json "shops". */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaShopRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString Zone;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString Type;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") TArray<FString> Items;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 PriceModifierPercent = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") bool bRobbable = false;
	/** Till range shown nowhere; the backend draws the payout from it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") TArray<int32> TillCash;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 FirLevel = 0;
	/** Gate such as "weapon_licence" for the whole shop. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString Requires;
	/** For the vehicle shop: which Vehicles column holds the price ("price_used"). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString VehiclePrice;
};

/** Root-level numbers of economy.json used by the game (defaults equal the source file). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaEconomyRulesRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 TimeRealSecondsPerGameDay = 14400;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 GatesWeaponLicenceLevel = 5;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") int32 NewPlayerProtectionPlaytimeMinutes = 180;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") FString NewPlayerProtectionTag = TEXT("New in town");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Economy") float PropertySafeZoneRadiusM = 50.f;
};

/** Why a purchase is refused before it is sent (the backend checks again and decides). */
UENUM(BlueprintType)
enum class EDabdabaPurchaseBlock : uint8
{
	None,
	UnknownShop,
	ItemNotSold,
	UnknownItem,
	BadQuantity,
	NeedsWeaponLicence,
	NotEnoughMoney,
	NoCharacter,
	GoldNotAccepted
};

namespace DabdabaEconomy
{
	DABDABA_API const FDabdabaEconomyRulesRow& GetEconomyRules(const UObject* WorldContext);

	/**
	 * Expected total the client sends with shop_buy (D-504): round_half_up(unit x quantity x (100 + modifier) / 100),
	 * rounded once per purchase as D-007 requires. Unit is Price, or PricePerUnit for metered goods.
	 */
	DABDABA_API int64 ExpectedTotal(double UnitPrice, int32 Quantity, int32 PriceModifierPercent);

	/** Unit price of an item in a shop, including vehicles priced from the Vehicles table. Returns false if unknown. */
	DABDABA_API bool GetUnitPrice(const UDabdabaContentSubsystem* Content, const FDabdabaShopRow& Shop, FName ItemId, double& OutUnitPrice);

	/** Reads a numeric column of any table row by name (used for vehicle prices owned by WS-E's row struct). */
	DABDABA_API bool ReadNumericField(const UDataTable* Table, FName RowName, FName FieldName, double& OutValue);

	/** "price_used" -> "PriceUsed", the generated column naming (docs/dev/CONTRACTS.md section 2). */
	DABDABA_API FName SnakeToPascal(const FString& Snake);
}
