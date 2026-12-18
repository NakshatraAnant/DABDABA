// Copyright [Working title]. All rights reserved.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "LiveOps/BharatLiveOpsTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "BharatStoreSubsystem.generated.h"

class IConsoleObject;

class FJsonObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatStoreChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FBharatStoreActionDone, FName, Action, bool, bOk, const FString&, Reason);

UCLASS()
class BHARAT_API UBharatStoreSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 LaunchCount = 0;
	UPROPERTY() int64 PlaytimeSeconds = 0;
	/** Last list from Nakama, so owned emotes work before the store has been opened. */
	UPROPERTY() TArray<FString> OwnedCosmetics;
};

/**
 * The store (docs/01 "Monetization design"): Gold packs, looks-only cosmetics in a weekly rotation, the 50-tier season
 * pass (free and premium tracks), VIP and the starter pack. Everything shown comes from store_catalog and every
 * grant is made by Nakama; no loot boxes, no random rewards and no Cash for sale (Online Gaming Act 2025).
 * The starter pack never appears on first launch and only after an hour of play (client and server both check).
 */
UCLASS()
class BHARAT_API UBharatStoreSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Bharat|Store")
	void RefreshCatalog();

	UFUNCTION(BlueprintCallable, Category = "Bharat|Store")
	void RefreshPass();

	/** Spends Gold on a featured cosmetic. Nakama checks the rotation, the price and ownership. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Store")
	void BuyCosmetic(const FString& CosmeticId);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Store")
	void ClaimPassTier(int32 Tier, bool bPremiumTrack);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Store")
	void ClaimVipDaily();

	UFUNCTION(BlueprintPure, Category = "Bharat|Store") const TArray<FBharatStoreOffer>& GetGoldPacks() const { return GoldPacks; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Store") const TArray<FBharatStoreOffer>& GetCosmetics() const { return Cosmetics; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Store") const TArray<FBharatStoreOffer>& GetVipTiers() const { return VipTiers; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Store") const FBharatPassStatus& GetPass() const { return Pass; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Store") FString GetPassSku() const { return PassSku; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Store") int32 GetPassPriceInr() const { return PassPriceInr; }
	/** Google's own price for the pass, or empty until it has arrived. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Store") FString GetPassPlayPrice() const { return PlayPrices.FindRef(PassSku); }
	UFUNCTION(BlueprintPure, Category = "Bharat|Store") bool IsVipActive() const { return !ActiveVipSku.IsEmpty(); }
	UFUNCTION(BlueprintPure, Category = "Bharat|Store") int64 GetRotationEndsUnix() const { return RotationEndsUnix; }

	/** Every cosmetic Nakama said this account owns (store_buy_cosmetic and the current rotation). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Store") const TArray<FString>& GetOwnedCosmetics() const { return OwnedCosmetics; }

	/** Server offer AND the client rule (second launch or later, an hour of play): never on first launch. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Store")
	bool ShouldShowStarterPack() const;

	/** Every Google Play product on offer now, without repeats. */
	static TArray<FString> CollectSkus(const TArray<FBharatStoreOffer>& Packs, const TArray<FBharatStoreOffer>& Vip, const FString& StarterSku, const FString& InPassSku);

	UFUNCTION(BlueprintPure, Category = "Bharat|Store") const FBharatStoreOffer& GetStarterPack() const { return StarterPack; }

	/** Distinct collections in the current rotation, in display order. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Store")
	TArray<FString> GetCollections() const;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Store") FBharatStoreChanged OnStoreChanged;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Store") FBharatStoreActionDone OnActionDone;

	/** Parses a store_catalog payload. Public and static for tests. */
	static bool ParseCatalog(const FJsonObject& Payload, TArray<FBharatStoreOffer>& OutPacks, TArray<FBharatStoreOffer>& OutCosmetics,
		TArray<FBharatStoreOffer>& OutVip, FBharatStoreOffer& OutStarter, bool& bOutStarterOffered, FString& OutActiveVip);

	static bool ParsePass(const FJsonObject& PassObject, FBharatPassStatus& OutPass);

	/** Sets the Play price strings once the billing subsystem has them. */
	void ApplyPlayPrices(const TMap<FString, FString>& PricesBySku);

private:
	bool TickPlaytime(float DeltaSeconds);
	void Persist() const;
	void Done(FName Action, bool bOk, const FString& Reason);

	void MergeOwned(const TArray<FString>& Ids);

	TArray<FString> OwnedCosmetics;
	TArray<FBharatStoreOffer> GoldPacks;
	TArray<FBharatStoreOffer> Cosmetics;
	TArray<FBharatStoreOffer> VipTiers;
	FBharatStoreOffer StarterPack;
	bool bStarterOffered = false;
	FString ActiveVipSku;
	FBharatPassStatus Pass;
	FString PassSku;
	int32 PassPriceInr = 0;
	int64 RotationEndsUnix = 0;
	TMap<FString, FString> PlayPrices;

	int32 LaunchCount = 0;
	int64 PlaytimeSeconds = 0;
	double UnsavedPlaytime = 0.0;
	FTSTicker::FDelegateHandle PlaytimeHandle;
	IConsoleObject* DebugCommand = nullptr;
};
