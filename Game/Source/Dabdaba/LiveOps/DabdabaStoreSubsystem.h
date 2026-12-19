// Copyright DABDABA. All rights reserved.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "LiveOps/DabdabaLiveOpsTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaStoreSubsystem.generated.h"

class IConsoleObject;

class FJsonObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaStoreChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDabdabaStoreActionDone, FName, Action, bool, bOk, const FString&, Reason);

UCLASS()
class DABDABA_API UDabdabaStoreSave : public USaveGame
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
class DABDABA_API UDabdabaStoreSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Store")
	void RefreshCatalog();

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Store")
	void RefreshPass();

	/** Spends Gold on a featured cosmetic. Nakama checks the rotation, the price and ownership. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Store")
	void BuyCosmetic(const FString& CosmeticId);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Store")
	void ClaimPassTier(int32 Tier, bool bPremiumTrack);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Store")
	void ClaimVipDaily();

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") const TArray<FDabdabaStoreOffer>& GetGoldPacks() const { return GoldPacks; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") const TArray<FDabdabaStoreOffer>& GetCosmetics() const { return Cosmetics; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") const TArray<FDabdabaStoreOffer>& GetVipTiers() const { return VipTiers; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") const FDabdabaPassStatus& GetPass() const { return Pass; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") FString GetPassSku() const { return PassSku; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") int32 GetPassPriceInr() const { return PassPriceInr; }
	/** Google's own price for the pass, or empty until it has arrived. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") FString GetPassPlayPrice() const { return PlayPrices.FindRef(PassSku); }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") bool IsVipActive() const { return !ActiveVipSku.IsEmpty(); }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") int64 GetRotationEndsUnix() const { return RotationEndsUnix; }

	/** Every cosmetic Nakama said this account owns (store_buy_cosmetic and the current rotation). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") const TArray<FString>& GetOwnedCosmetics() const { return OwnedCosmetics; }

	/** Server offer AND the client rule (second launch or later, an hour of play): never on first launch. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store")
	bool ShouldShowStarterPack() const;

	/** Every Google Play product on offer now, without repeats. */
	static TArray<FString> CollectSkus(const TArray<FDabdabaStoreOffer>& Packs, const TArray<FDabdabaStoreOffer>& Vip, const FString& StarterSku, const FString& InPassSku);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store") const FDabdabaStoreOffer& GetStarterPack() const { return StarterPack; }

	/** Distinct collections in the current rotation, in display order. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Store")
	TArray<FString> GetCollections() const;

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Store") FDabdabaStoreChanged OnStoreChanged;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Store") FDabdabaStoreActionDone OnActionDone;

	/** Parses a store_catalog payload. Public and static for tests. */
	static bool ParseCatalog(const FJsonObject& Payload, TArray<FDabdabaStoreOffer>& OutPacks, TArray<FDabdabaStoreOffer>& OutCosmetics,
		TArray<FDabdabaStoreOffer>& OutVip, FDabdabaStoreOffer& OutStarter, bool& bOutStarterOffered, FString& OutActiveVip);

	static bool ParsePass(const FJsonObject& PassObject, FDabdabaPassStatus& OutPass);

	/** Sets the Play price strings once the billing subsystem has them. */
	void ApplyPlayPrices(const TMap<FString, FString>& PricesBySku);

private:
	bool TickPlaytime(float DeltaSeconds);
	void Persist() const;
	void Done(FName Action, bool bOk, const FString& Reason);

	void MergeOwned(const TArray<FString>& Ids);

	TArray<FString> OwnedCosmetics;
	TArray<FDabdabaStoreOffer> GoldPacks;
	TArray<FDabdabaStoreOffer> Cosmetics;
	TArray<FDabdabaStoreOffer> VipTiers;
	FDabdabaStoreOffer StarterPack;
	bool bStarterOffered = false;
	FString ActiveVipSku;
	FDabdabaPassStatus Pass;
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
