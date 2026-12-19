// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Backend/DabdabaBackendTypes.h"
#include "Core/DabdabaTypes.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaEconomySubsystem.generated.h"

class FJsonObject;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaWalletChanged, const FDabdabaWallet&, Wallet);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaShopOpenRequested, FName, ShopId);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FDabdabaPurchaseResult, bool, bSuccess, const FString&, Reason);

/**
 * Client view of the player's money (docs/dev/CONTRACTS.md section 9). Nakama owns every rupee: this subsystem only
 * caches the last wallet the backend reported and sends purchases with an expected total and an idempotency key, so a
 * price change or a double tap never charges the player twice or a different amount.
 */
UCLASS()
class DABDABA_API UDabdabaEconomySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Economy")
	const FDabdabaWallet& GetWallet() const { return Wallet; }

	/** Asks wallet_get for the current balances. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Economy")
	void RefreshWallet();

	/** Buys through shop_buy. OnComplete gets the backend's answer; the wallet event fires on success. */
	void BuyItem(FName ShopId, FName ItemId, int32 Quantity, EDabdabaCurrency PayFrom, FDabdabaRpcComplete OnComplete);

	/** Blueprint version of BuyItem. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Economy", meta = (DisplayName = "Buy Item"))
	void BuyItemBP(FName ShopId, FName ItemId, int32 Quantity, EDabdabaCurrency PayFrom, FDabdabaPurchaseResult OnResult);

	/**
	 * Mirrors the backend's checks for the shop screen: the item is sold here, the quantity is sane, licence gates and
	 * the cached balance. OutTotal is the price the screen shows and the expected total sent with the purchase.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Economy")
	EDabdabaPurchaseBlock CheckPurchase(FName ShopId, FName ItemId, int32 Quantity, EDabdabaCurrency PayFrom, int64& OutTotal) const;

	/** Character used for wallet calls. Defaults to the local player's character from the player state. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Economy")
	void SetCharacterIdOverride(const FString& InCharacterId) { CharacterIdOverride = InCharacterId; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Economy")
	FString GetActiveCharacterId() const;

	/** Applies a wallet from any backend response ({cash,bank,gold} or {wallet:{...}}). Returns false if none found. */
	bool ApplyWalletFromResponse(const TSharedPtr<FJsonObject>& Payload);

	/** Parses {cash, bank, gold}. Public for tests. */
	static bool ParseWallet(const FJsonObject& Object, FDabdabaWallet& OutWallet);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Economy")
	FDabdabaWalletChanged OnWalletChanged;

	/** The player pressed "Buy" at a shop: the shop screen opens for this Shops row. */
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Economy")
	FDabdabaShopOpenRequested OnShopOpenRequested;

private:
	void SetWallet(const FDabdabaWallet& NewWallet);

	FDabdabaWallet Wallet;
	bool bHasWallet = false;
	FString CharacterIdOverride;
	/** Purchases waiting for an answer, so a double tap on Buy does not send a second request. */
	TSet<FString> PendingPurchases;
};
