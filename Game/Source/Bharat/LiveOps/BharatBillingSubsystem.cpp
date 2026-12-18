// Copyright [Working title]. All rights reserved.

#include "LiveOps/BharatBillingSubsystem.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Backend/BharatBackendTypes.h"
#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Engine/GameInstance.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Interfaces/OnlinePurchaseInterface.h"
#include "Interfaces/OnlineStoreInterfaceV2.h"
#include "LiveOps/BharatLiveOpsTypes.h"
#include "LiveOps/BharatStoreSubsystem.h"
#include "OnlineSubsystem.h"
#include "Platform/BharatAnalyticsSubsystem.h"
#include "Platform/BharatCrashReportingSubsystem.h"

namespace
{
	IOnlineSubsystem* PlayStore()
	{
		return IOnlineSubsystem::Get(TEXT("GooglePlay"));
	}

	FUniqueNetIdPtr LocalUser()
	{
		IOnlineSubsystem* Subsystem = PlayStore();
		const IOnlineIdentityPtr Identity = Subsystem ? Subsystem->GetIdentityInterface() : nullptr;
		return Identity.IsValid() ? Identity->GetUniquePlayerId(0) : nullptr;
	}
}

bool UBharatBillingSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UBharatBillingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UBharatContentSubsystem>();
	Super::Initialize(Collection);
	if (UBharatBackendSubsystem* Backend = Collection.InitializeDependency<UBharatBackendSubsystem>())
	{
		Backend->OnSessionChanged.AddUniqueDynamic(this, &UBharatBillingSubsystem::RestorePurchases_OnSession);
	}
}

void UBharatBillingSubsystem::RestorePurchases_OnSession(bool bSignedIn)
{
	if (bSignedIn)
	{
		RestorePurchases();
	}
}

bool UBharatBillingSubsystem::IsAvailable() const
{
	IOnlineSubsystem* Subsystem = PlayStore();
	return Subsystem && Subsystem->GetPurchaseInterface().IsValid() && LocalUser().IsValid();
}

bool UBharatBillingSubsystem::IsKnownSku(const FString& Sku) const
{
	const UBharatContentSubsystem* Content = GetGameInstance()->GetSubsystem<UBharatContentSubsystem>();
	if (!Content)
	{
		return false;
	}
	for (const FBharatStoreProductRow* Row : Content->GetAllRows<FBharatStoreProductRow>(TEXT("GoldPacks")))
	{
		if (Row && Row->Sku == Sku)
		{
			return true;
		}
	}
	for (const FBharatVipTierRow* Row : Content->GetAllRows<FBharatVipTierRow>(TEXT("VipTiers")))
	{
		if (Row && Row->Sku == Sku)
		{
			return true;
		}
	}
	// The pass and starter pack SKUs come from store_catalog.
	const UBharatStoreSubsystem* Store = GetGameInstance()->GetSubsystem<UBharatStoreSubsystem>();
	return Store && (Sku == Store->GetPassSku() || Sku == Store->GetStarterPack().Id);
}

bool UBharatBillingSubsystem::IsConsumable(const FString& Sku) const
{
	const UBharatContentSubsystem* Content = GetGameInstance()->GetSubsystem<UBharatContentSubsystem>();
	if (Content)
	{
		for (const FBharatStoreProductRow* Row : Content->GetAllRows<FBharatStoreProductRow>(TEXT("GoldPacks")))
		{
			if (Row && Row->Sku == Sku)
			{
				return true;
			}
		}
	}
	const UBharatStoreSubsystem* Store = GetGameInstance()->GetSubsystem<UBharatStoreSubsystem>();
	return Store && !Sku.IsEmpty() && Sku == Store->GetStarterPack().Id;
}

void UBharatBillingSubsystem::Purchase(const FString& Sku)
{
	if (IsBusy())
	{
		// A second tap must not end or report on the purchase that is still open in Google's sheet.
		UE_LOG(LogBharatLiveOps, Verbose, TEXT("Purchase of %s ignored: %s is still open"), *Sku, *PendingSku);
		return;
	}
	if (Sku.IsEmpty() || !IsKnownSku(Sku))
	{
		Finish(Sku, EBharatPurchaseOutcome::Failed, TEXT("sku_unknown"));
		return;
	}
	IOnlineSubsystem* Subsystem = PlayStore();
	const IOnlinePurchasePtr Purchases = Subsystem ? Subsystem->GetPurchaseInterface() : nullptr;
	const FUniqueNetIdPtr User = LocalUser();
	if (!Purchases.IsValid() || !User.IsValid())
	{
		Finish(Sku, EBharatPurchaseOutcome::Failed, TEXT("billing_unavailable"));
		return;
	}
	PendingSku = Sku;
	FPurchaseCheckoutRequest Request;
	// Gold packs and the starter pack are consumable; the pass and VIP are acknowledged, not consumed.
	const bool bConsumable = IsConsumable(Sku);
	Request.AddPurchaseOffer(FOfferNamespace(), Sku, 1, bConsumable);
	Purchases->Checkout(*User, Request, FOnPurchaseCheckoutComplete::CreateWeakLambda(this, [this, Sku](const FOnlineError& Error, const TSharedRef<FPurchaseReceipt>& Receipt)
	{
		if (Receipt->TransactionState == EPurchaseTransactionState::Canceled)
		{
			Finish(Sku, EBharatPurchaseOutcome::Cancelled, FString());
			return;
		}
		if (Receipt->TransactionState == EPurchaseTransactionState::Deferred)
		{
			Finish(Sku, EBharatPurchaseOutcome::Pending, FString());
			return;
		}
		if (!Error.WasSuccessful() || Receipt->TransactionState != EPurchaseTransactionState::Purchased)
		{
			Finish(Sku, EBharatPurchaseOutcome::Failed, Error.GetErrorCode());
			return;
		}
		for (const FPurchaseReceipt::FReceiptOfferEntry& Offer : Receipt->ReceiptOffers)
		{
			for (const FPurchaseReceipt::FLineItemInfo& Item : Offer.LineItems)
			{
				ValidateReceipt(Item.ItemName.IsEmpty() ? Sku : Item.ItemName, Receipt->TransactionId, Item.ValidationInfo);
			}
		}
	}));
}

void UBharatBillingSubsystem::RestorePurchases()
{
	IOnlineSubsystem* Subsystem = PlayStore();
	const IOnlinePurchasePtr Purchases = Subsystem ? Subsystem->GetPurchaseInterface() : nullptr;
	const FUniqueNetIdPtr User = LocalUser();
	if (!Purchases.IsValid() || !User.IsValid())
	{
		return;
	}
	Purchases->QueryReceipts(*User, /*bRestoreReceipts*/ true, FOnQueryReceiptsComplete::CreateWeakLambda(this, [this, Purchases, User](const FOnlineError& Error)
	{
		if (!Error.WasSuccessful())
		{
			return;
		}
		TArray<FPurchaseReceipt> Receipts;
		Purchases->GetReceipts(*User, Receipts);
		for (const FPurchaseReceipt& Receipt : Receipts)
		{
			if (Receipt.TransactionState != EPurchaseTransactionState::Purchased && Receipt.TransactionState != EPurchaseTransactionState::Restored)
			{
				continue;
			}
			for (const FPurchaseReceipt::FReceiptOfferEntry& Offer : Receipt.ReceiptOffers)
			{
				for (const FPurchaseReceipt::FLineItemInfo& Item : Offer.LineItems)
				{
					// iap_validate is idempotent on the token: an already-granted purchase returns duplicate:true.
					ValidateReceipt(Item.ItemName, Receipt.TransactionId, Item.ValidationInfo);
				}
			}
		}
	}));
}

void UBharatBillingSubsystem::ValidateReceipt(const FString& Sku, const FString& ReceiptId, const FString& Token)
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	if (!Backend || Token.IsEmpty() || InFlightTokens.Contains(Token))
	{
		if (Token.IsEmpty())
		{
			Finish(Sku, EBharatPurchaseOutcome::Failed, TEXT("no_purchase_token"));
		}
		return;
	}
	InFlightTokens.Add(Token);
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("sku"), Sku);
	Payload->SetStringField(TEXT("purchase_token"), Token);
	if (const UBharatEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UBharatEconomySubsystem>(); Economy && !Economy->GetActiveCharacterId().IsEmpty())
	{
		Payload->SetStringField(TEXT("character_id"), Economy->GetActiveCharacterId());
	}
	Backend->CallRpc(TEXT("iap_validate"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, Sku, ReceiptId, Token](const FBharatRpcResult& Result)
	{
		InFlightTokens.Remove(Token);
		if (!Result.bOk)
		{
			// Transport failures keep the receipt unfinalised so RestorePurchases retries; refusals are final.
			const bool bTransport = Result.Reason == TEXT("timeout") || Result.Reason == TEXT("no_connection") || Result.HttpStatus == 0 || Result.HttpStatus >= 500;
			if (!bTransport)
			{
				if (UBharatCrashReportingSubsystem* Crash = GetGameInstance()->GetSubsystem<UBharatCrashReportingSubsystem>())
				{
					Crash->RecordNonFatal(TEXT("iap"), FString::Printf(TEXT("%s rejected: %s"), *Sku, *Result.Reason));
				}
			}
			Finish(Sku, bTransport ? EBharatPurchaseOutcome::Pending : EBharatPurchaseOutcome::Rejected, Result.Reason);
			return;
		}
		IOnlineSubsystem* Subsystem = PlayStore();
		const IOnlinePurchasePtr Purchases = Subsystem ? Subsystem->GetPurchaseInterface() : nullptr;
		if (const FUniqueNetIdPtr User = LocalUser(); Purchases.IsValid() && User.IsValid())
		{
			Purchases->FinalizePurchase(*User, ReceiptId);
		}
		if (UBharatEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UBharatEconomySubsystem>())
		{
			Economy->RefreshWallet();
		}
		if (UBharatStoreSubsystem* Store = GetGameInstance()->GetSubsystem<UBharatStoreSubsystem>())
		{
			Store->RefreshCatalog();
		}
		Finish(Sku, EBharatPurchaseOutcome::Granted, FString());
	}));
}

void UBharatBillingSubsystem::QueryPrices(const TArray<FString>& Skus)
{
	IOnlineSubsystem* Subsystem = PlayStore();
	const IOnlineStoreV2Ptr StoreV2 = Subsystem ? Subsystem->GetStoreV2Interface() : nullptr;
	const FUniqueNetIdPtr User = LocalUser();
	if (!StoreV2.IsValid() || !User.IsValid() || Skus.Num() == 0)
	{
		return;
	}
	TArray<FUniqueOfferId> Ids(Skus);
	StoreV2->QueryOffersById(*User, Ids, FOnQueryOnlineStoreOffersComplete::CreateWeakLambda(this, [this, StoreV2](bool bOk, const TArray<FUniqueOfferId>& OfferIds, const FString&)
	{
		if (!bOk)
		{
			return;
		}
		TMap<FString, FString> Prices;
		for (const FUniqueOfferId& Id : OfferIds)
		{
			if (const TSharedPtr<FOnlineStoreOffer> Offer = StoreV2->GetOffer(Id))
			{
				Prices.Add(Id, Offer->GetDisplayPrice().ToString());
			}
		}
		if (UBharatStoreSubsystem* Store = GetGameInstance()->GetSubsystem<UBharatStoreSubsystem>())
		{
			Store->ApplyPlayPrices(Prices);
		}
	}));
}

void UBharatBillingSubsystem::Finish(const FString& Sku, EBharatPurchaseOutcome Outcome, const FString& Reason)
{
	if (Sku == PendingSku)
	{
		PendingSku.Reset();
	}
	if (UBharatAnalyticsSubsystem* Analytics = GetGameInstance()->GetSubsystem<UBharatAnalyticsSubsystem>())
	{
		Analytics->LogEvent(TEXT("iap_result"), {{TEXT("sku"), Sku}, {TEXT("outcome"), StaticEnum<EBharatPurchaseOutcome>()->GetNameStringByValue(static_cast<int64>(Outcome))}});
	}
	UE_LOG(LogBharatLiveOps, Log, TEXT("Purchase %s: %s %s"), *Sku, *StaticEnum<EBharatPurchaseOutcome>()->GetNameStringByValue(static_cast<int64>(Outcome)), *Reason);
	OnPurchaseFinished.Broadcast(Sku, Outcome, Reason);
}
