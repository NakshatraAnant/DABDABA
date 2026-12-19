// Copyright DABDABA. All rights reserved.

#include "LiveOps/DabdabaBillingSubsystem.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Backend/DabdabaBackendTypes.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Engine/GameInstance.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Interfaces/OnlinePurchaseInterface.h"
#include "Interfaces/OnlineStoreInterfaceV2.h"
#include "LiveOps/DabdabaLiveOpsTypes.h"
#include "LiveOps/DabdabaStoreSubsystem.h"
#include "OnlineSubsystem.h"
#include "Platform/DabdabaAnalyticsSubsystem.h"
#include "Platform/DabdabaCrashReportingSubsystem.h"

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

bool UDabdabaBillingSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UDabdabaBillingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UDabdabaContentSubsystem>();
	Super::Initialize(Collection);
	if (UDabdabaBackendSubsystem* Backend = Collection.InitializeDependency<UDabdabaBackendSubsystem>())
	{
		Backend->OnSessionChanged.AddUniqueDynamic(this, &UDabdabaBillingSubsystem::RestorePurchases_OnSession);
	}
}

void UDabdabaBillingSubsystem::RestorePurchases_OnSession(bool bSignedIn)
{
	if (bSignedIn)
	{
		RestorePurchases();
	}
}

bool UDabdabaBillingSubsystem::IsAvailable() const
{
	IOnlineSubsystem* Subsystem = PlayStore();
	return Subsystem && Subsystem->GetPurchaseInterface().IsValid() && LocalUser().IsValid();
}

bool UDabdabaBillingSubsystem::IsKnownSku(const FString& Sku) const
{
	const UDabdabaContentSubsystem* Content = GetGameInstance()->GetSubsystem<UDabdabaContentSubsystem>();
	if (!Content)
	{
		return false;
	}
	for (const FDabdabaStoreProductRow* Row : Content->GetAllRows<FDabdabaStoreProductRow>(TEXT("GoldPacks")))
	{
		if (Row && Row->Sku == Sku)
		{
			return true;
		}
	}
	for (const FDabdabaVipTierRow* Row : Content->GetAllRows<FDabdabaVipTierRow>(TEXT("VipTiers")))
	{
		if (Row && Row->Sku == Sku)
		{
			return true;
		}
	}
	// The pass and starter pack SKUs come from store_catalog.
	const UDabdabaStoreSubsystem* Store = GetGameInstance()->GetSubsystem<UDabdabaStoreSubsystem>();
	return Store && (Sku == Store->GetPassSku() || Sku == Store->GetStarterPack().Id);
}

bool UDabdabaBillingSubsystem::IsConsumable(const FString& Sku) const
{
	const UDabdabaContentSubsystem* Content = GetGameInstance()->GetSubsystem<UDabdabaContentSubsystem>();
	if (Content)
	{
		for (const FDabdabaStoreProductRow* Row : Content->GetAllRows<FDabdabaStoreProductRow>(TEXT("GoldPacks")))
		{
			if (Row && Row->Sku == Sku)
			{
				return true;
			}
		}
	}
	const UDabdabaStoreSubsystem* Store = GetGameInstance()->GetSubsystem<UDabdabaStoreSubsystem>();
	return Store && !Sku.IsEmpty() && Sku == Store->GetStarterPack().Id;
}

void UDabdabaBillingSubsystem::Purchase(const FString& Sku)
{
	if (IsBusy())
	{
		// A second tap must not end or report on the purchase that is still open in Google's sheet.
		UE_LOG(LogDabdabaLiveOps, Verbose, TEXT("Purchase of %s ignored: %s is still open"), *Sku, *PendingSku);
		return;
	}
	if (Sku.IsEmpty() || !IsKnownSku(Sku))
	{
		Finish(Sku, EDabdabaPurchaseOutcome::Failed, TEXT("sku_unknown"));
		return;
	}
	IOnlineSubsystem* Subsystem = PlayStore();
	const IOnlinePurchasePtr Purchases = Subsystem ? Subsystem->GetPurchaseInterface() : nullptr;
	const FUniqueNetIdPtr User = LocalUser();
	if (!Purchases.IsValid() || !User.IsValid())
	{
		Finish(Sku, EDabdabaPurchaseOutcome::Failed, TEXT("billing_unavailable"));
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
			Finish(Sku, EDabdabaPurchaseOutcome::Cancelled, FString());
			return;
		}
		if (Receipt->TransactionState == EPurchaseTransactionState::Deferred)
		{
			Finish(Sku, EDabdabaPurchaseOutcome::Pending, FString());
			return;
		}
		if (!Error.WasSuccessful() || Receipt->TransactionState != EPurchaseTransactionState::Purchased)
		{
			Finish(Sku, EDabdabaPurchaseOutcome::Failed, Error.GetErrorCode());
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

void UDabdabaBillingSubsystem::RestorePurchases()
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

void UDabdabaBillingSubsystem::ValidateReceipt(const FString& Sku, const FString& ReceiptId, const FString& Token)
{
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	if (!Backend || Token.IsEmpty() || InFlightTokens.Contains(Token))
	{
		if (Token.IsEmpty())
		{
			Finish(Sku, EDabdabaPurchaseOutcome::Failed, TEXT("no_purchase_token"));
		}
		return;
	}
	InFlightTokens.Add(Token);
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("sku"), Sku);
	Payload->SetStringField(TEXT("purchase_token"), Token);
	if (const UDabdabaEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UDabdabaEconomySubsystem>(); Economy && !Economy->GetActiveCharacterId().IsEmpty())
	{
		Payload->SetStringField(TEXT("character_id"), Economy->GetActiveCharacterId());
	}
	Backend->CallRpc(TEXT("iap_validate"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, Sku, ReceiptId, Token](const FDabdabaRpcResult& Result)
	{
		InFlightTokens.Remove(Token);
		if (!Result.bOk)
		{
			// Transport failures keep the receipt unfinalised so RestorePurchases retries; refusals are final.
			const bool bTransport = Result.Reason == TEXT("timeout") || Result.Reason == TEXT("no_connection") || Result.HttpStatus == 0 || Result.HttpStatus >= 500;
			if (!bTransport)
			{
				if (UDabdabaCrashReportingSubsystem* Crash = GetGameInstance()->GetSubsystem<UDabdabaCrashReportingSubsystem>())
				{
					Crash->RecordNonFatal(TEXT("iap"), FString::Printf(TEXT("%s rejected: %s"), *Sku, *Result.Reason));
				}
			}
			Finish(Sku, bTransport ? EDabdabaPurchaseOutcome::Pending : EDabdabaPurchaseOutcome::Rejected, Result.Reason);
			return;
		}
		IOnlineSubsystem* Subsystem = PlayStore();
		const IOnlinePurchasePtr Purchases = Subsystem ? Subsystem->GetPurchaseInterface() : nullptr;
		if (const FUniqueNetIdPtr User = LocalUser(); Purchases.IsValid() && User.IsValid())
		{
			Purchases->FinalizePurchase(*User, ReceiptId);
		}
		if (UDabdabaEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UDabdabaEconomySubsystem>())
		{
			Economy->RefreshWallet();
		}
		if (UDabdabaStoreSubsystem* Store = GetGameInstance()->GetSubsystem<UDabdabaStoreSubsystem>())
		{
			Store->RefreshCatalog();
		}
		Finish(Sku, EDabdabaPurchaseOutcome::Granted, FString());
	}));
}

void UDabdabaBillingSubsystem::QueryPrices(const TArray<FString>& Skus)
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
		if (UDabdabaStoreSubsystem* Store = GetGameInstance()->GetSubsystem<UDabdabaStoreSubsystem>())
		{
			Store->ApplyPlayPrices(Prices);
		}
	}));
}

void UDabdabaBillingSubsystem::Finish(const FString& Sku, EDabdabaPurchaseOutcome Outcome, const FString& Reason)
{
	if (Sku == PendingSku)
	{
		PendingSku.Reset();
	}
	if (UDabdabaAnalyticsSubsystem* Analytics = GetGameInstance()->GetSubsystem<UDabdabaAnalyticsSubsystem>())
	{
		Analytics->LogEvent(TEXT("iap_result"), {{TEXT("sku"), Sku}, {TEXT("outcome"), StaticEnum<EDabdabaPurchaseOutcome>()->GetNameStringByValue(static_cast<int64>(Outcome))}});
	}
	UE_LOG(LogDabdabaLiveOps, Log, TEXT("Purchase %s: %s %s"), *Sku, *StaticEnum<EDabdabaPurchaseOutcome>()->GetNameStringByValue(static_cast<int64>(Outcome)), *Reason);
	OnPurchaseFinished.Broadcast(Sku, Outcome, Reason);
}
