// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaBillingSubsystem.generated.h"

UENUM(BlueprintType)
enum class EDabdabaPurchaseOutcome : uint8
{
	Granted,
	Cancelled,
	/** Google Play accepted payment but it is pending (UPI collect, cash); it is granted when it completes. */
	Pending,
	Failed,
	/** Google Play charged but Nakama refused the token (fraud, refunded, wrong product). */
	Rejected
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDabdabaPurchaseFinished, const FString&, Sku, EDabdabaPurchaseOutcome, Outcome, const FString&, Reason);

/**
 * Google Play Billing through OnlineSubsystemGooglePlay's purchase interface. Every receipt goes to iap_validate,
 * which checks it with the Google Play Developer API and grants on the ledger; only then is the purchase finalised
 * (consumed or acknowledged). Unfinalised receipts are re-validated at start, so a crash mid-purchase never loses Gold.
 */
UCLASS()
class DABDABA_API UDabdabaBillingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Starts a Google Play purchase for a store SKU (Gold pack, pass, VIP, starter pack). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Billing")
	void Purchase(const FString& Sku);

	/** Re-validates receipts Google Play still holds (restores pending and interrupted purchases). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Billing")
	void RestorePurchases();

	/** Asks Google Play for localised prices of the given SKUs and passes them to the store. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Billing")
	void QueryPrices(const TArray<FString>& Skus);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Billing")
	bool IsAvailable() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Billing")
	bool IsBusy() const { return !PendingSku.IsEmpty(); }

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Billing")
	FDabdabaPurchaseFinished OnPurchaseFinished;

	/** True for SKUs the store sells; anything else is refused before Google Play is asked. */
	bool IsKnownSku(const FString& Sku) const;
	/** Bought again and again: the GoldPacks rows and the starter pack. The pass and VIP are acknowledged, not consumed. */
	bool IsConsumable(const FString& Sku) const;

private:
	UFUNCTION()
	void RestorePurchases_OnSession(bool bSignedIn);

	void ValidateReceipt(const FString& Sku, const FString& ReceiptId, const FString& Token);
	void Finish(const FString& Sku, EDabdabaPurchaseOutcome Outcome, const FString& Reason);

	FString PendingSku;
	TSet<FString> InFlightTokens;
};
