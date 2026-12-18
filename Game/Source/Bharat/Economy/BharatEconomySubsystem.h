// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Backend/BharatBackendTypes.h"
#include "Core/BharatTypes.h"
#include "Economy/BharatEconomyTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "BharatEconomySubsystem.generated.h"

class FJsonObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatWalletChanged, const FBharatWallet&, Wallet);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatShopOpenRequested, FName, ShopId);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FBharatPurchaseResult, bool, bSuccess, const FString&, Reason);

/**
 * Client view of the player's money (docs/dev/CONTRACTS.md section 9). Nakama owns every rupee: this subsystem only
 * caches the last wallet the backend reported and sends purchases with an expected total and an idempotency key, so a
 * price change or a double tap never charges the player twice or a different amount.
 */
UCLASS()
class BHARAT_API UBharatEconomySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Economy")
	const FBharatWallet& GetWallet() const { return Wallet; }

	/** Asks wallet_get for the current balances. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Economy")
	void RefreshWallet();

	/** Buys through shop_buy. OnComplete gets the backend's answer; the wallet event fires on success. */
	void BuyItem(FName ShopId, FName ItemId, int32 Quantity, EBharatCurrency PayFrom, FBharatRpcComplete OnComplete);

	/** Blueprint version of BuyItem. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Economy", meta = (DisplayName = "Buy Item"))
	void BuyItemBP(FName ShopId, FName ItemId, int32 Quantity, EBharatCurrency PayFrom, FBharatPurchaseResult OnResult);

	/**
	 * Mirrors the backend's checks for the shop screen: the item is sold here, the quantity is sane, licence gates and
	 * the cached balance. OutTotal is the price the screen shows and the expected total sent with the purchase.
	 */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Economy")
	EBharatPurchaseBlock CheckPurchase(FName ShopId, FName ItemId, int32 Quantity, EBharatCurrency PayFrom, int64& OutTotal) const;

	/** Character used for wallet calls. Defaults to the local player's character from the player state. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Economy")
	void SetCharacterIdOverride(const FString& InCharacterId) { CharacterIdOverride = InCharacterId; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Economy")
	FString GetActiveCharacterId() const;

	/** Applies a wallet from any backend response ({cash,bank,gold} or {wallet:{...}}). Returns false if none found. */
	bool ApplyWalletFromResponse(const TSharedPtr<FJsonObject>& Payload);

	/** Parses {cash, bank, gold}. Public for tests. */
	static bool ParseWallet(const FJsonObject& Object, FBharatWallet& OutWallet);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Economy")
	FBharatWalletChanged OnWalletChanged;

	/** The player pressed "Buy" at a shop: the shop screen opens for this Shops row. */
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Economy")
	FBharatShopOpenRequested OnShopOpenRequested;

private:
	void SetWallet(const FBharatWallet& NewWallet);

	FBharatWallet Wallet;
	bool bHasWallet = false;
	FString CharacterIdOverride;
	/** Purchases waiting for an answer, so a double tap on Buy does not send a second request. */
	TSet<FString> PendingPurchases;
};
