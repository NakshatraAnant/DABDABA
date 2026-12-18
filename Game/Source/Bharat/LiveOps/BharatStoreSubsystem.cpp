// Copyright [Working title]. All rights reserved.

#include "LiveOps/BharatStoreSubsystem.h"

#include "LiveOps/BharatBillingSubsystem.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatBackendSubsystem.h"
#include "Backend/BharatBackendTypes.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Platform/BharatAnalyticsSubsystem.h"
#include "Rules/StoreRules.h"

namespace
{
	const TCHAR* StoreSlot = TEXT("BharatStore");

	FBharatStoreOffer OfferFromJson(const FJsonObject& Object, const TCHAR* Kind)
	{
		FBharatStoreOffer Offer;
		Offer.Id = BharatBackendJson::GetString(Object, TEXT("sku"), BharatBackendJson::GetString(Object, TEXT("id")));
		Offer.Kind = BharatBackendJson::GetString(Object, TEXT("kind"), Kind);
		Offer.DisplayName = BharatBackendJson::GetString(Object, TEXT("name"), Offer.Id);
		Offer.PriceInr = static_cast<int32>(BharatBackendJson::GetInt64(Object, TEXT("price_inr")));
		Offer.PriceGold = FCString::Strcmp(Kind, TEXT("cosmetic")) == 0 ? static_cast<int32>(BharatBackendJson::GetInt64(Object, TEXT("gold"))) : 0;
		Offer.GoldAmount = FCString::Strcmp(Kind, TEXT("cosmetic")) == 0 ? 0
			: static_cast<int32>(BharatBackendJson::GetInt64(Object, TEXT("gold")) + BharatBackendJson::GetInt64(Object, TEXT("first_purchase_bonus")));
		Offer.Collection = BharatBackendJson::GetString(Object, TEXT("collection"));
		Offer.bOwned = BharatBackendJson::GetBool(Object, TEXT("owned"));
		Offer.bFeatured = FCString::Strcmp(Kind, TEXT("cosmetic")) == 0;
		return Offer;
	}

	void ReadArray(const FJsonObject& Object, const FString& Field, const TCHAR* Kind, TArray<FBharatStoreOffer>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		if (Object.TryGetArrayField(Field, Array))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Array)
			{
				const TSharedPtr<FJsonObject>* Item = nullptr;
				if (Value.IsValid() && Value->TryGetObject(Item) && Item->IsValid())
				{
					FBharatStoreOffer Offer = OfferFromJson(**Item, Kind);
					if (!Offer.Id.IsEmpty())
					{
						Out.Add(MoveTemp(Offer));
					}
				}
			}
		}
	}
}

void UBharatStoreSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (const UBharatStoreSave* Saved = Cast<UBharatStoreSave>(UGameplayStatics::LoadGameFromSlot(StoreSlot, 0)))
	{
		LaunchCount = Saved->LaunchCount;
		PlaytimeSeconds = Saved->PlaytimeSeconds;
		OwnedCosmetics = Saved->OwnedCosmetics;
	}
	if (!IsRunningDedicatedServer())
	{
		++LaunchCount;
		Persist();
		PlaytimeHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBharatStoreSubsystem::TickPlaytime), 1.f);
	}
#if BHARAT_WITH_DEBUG_COMMANDS
	DebugCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("Bharat.Store.Status"),
		TEXT("Bharat.Store.Status [refresh] - lists what the store shows and whether Google Play purchases work"),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			if (Args.Num() > 0 && Args[0] == TEXT("refresh"))
			{
				RefreshCatalog();
				RefreshPass();
			}
			const UBharatBillingSubsystem* Billing = GetGameInstance()->GetSubsystem<UBharatBillingSubsystem>();
			UE_LOG(LogBharatLiveOps, Display, TEXT("Store: %d cosmetics, %d gold packs, %d owned, pass tier %d of %d, VIP %s, billing %s, %d Play prices"),
				Cosmetics.Num(), GoldPacks.Num(), OwnedCosmetics.Num(), Pass.ReachedTier, Pass.Tiers, ActiveVipSku.IsEmpty() ? TEXT("none") : *ActiveVipSku,
				Billing && Billing->IsAvailable() ? TEXT("available") : TEXT("unavailable"), PlayPrices.Num());
		}));
#endif
}

void UBharatStoreSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(PlaytimeHandle);
	if (DebugCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(DebugCommand);
		DebugCommand = nullptr;
	}
	if (UnsavedPlaytime > 0.0)
	{
		Persist();
	}
	Super::Deinitialize();
}

bool UBharatStoreSubsystem::TickPlaytime(float DeltaSeconds)
{
	const UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	if (Backend && Backend->IsSignedIn())
	{
		UnsavedPlaytime += DeltaSeconds;
		if (UnsavedPlaytime >= 60.0)
		{
			PlaytimeSeconds += static_cast<int64>(UnsavedPlaytime);
			UnsavedPlaytime = 0.0;
			Persist();
		}
	}
	return true;
}

void UBharatStoreSubsystem::Persist() const
{
	UBharatStoreSave* Data = Cast<UBharatStoreSave>(UGameplayStatics::CreateSaveGameObject(UBharatStoreSave::StaticClass()));
	Data->LaunchCount = LaunchCount;
	Data->PlaytimeSeconds = PlaytimeSeconds + static_cast<int64>(UnsavedPlaytime);
	Data->OwnedCosmetics = OwnedCosmetics;
	UGameplayStatics::SaveGameToSlot(Data, StoreSlot, 0);
}

void UBharatStoreSubsystem::MergeOwned(const TArray<FString>& Ids)
{
	const int32 Before = OwnedCosmetics.Num();
	for (const FString& Id : Ids)
	{
		OwnedCosmetics.AddUnique(Id);
	}
	if (OwnedCosmetics.Num() != Before)
	{
		Persist();
	}
}

bool UBharatStoreSubsystem::ParseCatalog(const FJsonObject& Payload, TArray<FBharatStoreOffer>& OutPacks, TArray<FBharatStoreOffer>& OutCosmetics,
	TArray<FBharatStoreOffer>& OutVip, FBharatStoreOffer& OutStarter, bool& bOutStarterOffered, FString& OutActiveVip)
{
	OutPacks.Reset();
	OutCosmetics.Reset();
	OutVip.Reset();
	ReadArray(Payload, TEXT("packs"), TEXT("gold_pack"), OutPacks);
	ReadArray(Payload, TEXT("cosmetics"), TEXT("cosmetic"), OutCosmetics);
	OutActiveVip.Reset();
	if (const TSharedPtr<FJsonObject> Vip = BharatBackendJson::GetObject(Payload, TEXT("vip")))
	{
		ReadArray(*Vip, TEXT("tiers"), TEXT("vip"), OutVip);
		if (const TSharedPtr<FJsonObject> Active = BharatBackendJson::GetObject(*Vip, TEXT("active")))
		{
			OutActiveVip = BharatBackendJson::GetString(*Active, TEXT("sku"));
		}
	}
	const TSharedPtr<FJsonObject> Starter = BharatBackendJson::GetObject(Payload, TEXT("starter_pack_offer"));
	bOutStarterOffered = Starter.IsValid();
	OutStarter = Starter.IsValid() ? OfferFromJson(*Starter, TEXT("starter_pack")) : FBharatStoreOffer();
	if (Starter.IsValid())
	{
		if (const TSharedPtr<FJsonObject> Contents = BharatBackendJson::GetObject(*Starter, TEXT("contents")))
		{
			OutStarter.GoldAmount = static_cast<int32>(BharatBackendJson::GetInt64(*Contents, TEXT("gold")));
		}
	}
	return Payload.HasField(TEXT("packs"));
}

bool UBharatStoreSubsystem::ParsePass(const FJsonObject& PassObject, FBharatPassStatus& OutPass)
{
	OutPass.Season = static_cast<int32>(BharatBackendJson::GetInt64(PassObject, TEXT("season")));
	OutPass.EndsUnixMs = BharatBackendJson::GetInt64(PassObject, TEXT("ends_ms"));
	OutPass.Tiers = static_cast<int32>(BharatBackendJson::GetInt64(PassObject, TEXT("tiers"), 50));
	OutPass.XpPerTier = static_cast<int32>(BharatBackendJson::GetInt64(PassObject, TEXT("xp_per_tier"), 1000));
	OutPass.Xp = BharatBackendJson::GetInt64(PassObject, TEXT("xp"));
	OutPass.bPremium = BharatBackendJson::GetBool(PassObject, TEXT("premium"));
	OutPass.ReachedTier = PassObject.HasField(TEXT("tier"))
		? static_cast<int32>(BharatBackendJson::GetInt64(PassObject, TEXT("tier")))
		: bharat::rules::PassTierForXp(OutPass.Xp, OutPass.XpPerTier, OutPass.Tiers);
	OutPass.ClaimedFree.Reset();
	OutPass.ClaimedPremium.Reset();
	const TArray<TSharedPtr<FJsonValue>>* Claimed = nullptr;
	if (PassObject.TryGetArrayField(TEXT("claimed"), Claimed))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Claimed)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			if (Value.IsValid() && Value->TryGetObject(Item) && Item->IsValid())
			{
				const int32 Tier = static_cast<int32>(BharatBackendJson::GetInt64(**Item, TEXT("tier")));
				(BharatBackendJson::GetString(**Item, TEXT("track")) == TEXT("premium") ? OutPass.ClaimedPremium : OutPass.ClaimedFree).AddUnique(Tier);
			}
		}
	}
	return OutPass.Tiers > 0;
}

TArray<FString> UBharatStoreSubsystem::CollectSkus(const TArray<FBharatStoreOffer>& Packs, const TArray<FBharatStoreOffer>& Vip, const FString& StarterSku, const FString& InPassSku)
{
	TArray<FString> Skus;
	auto Add = [&Skus](const FString& Sku)
	{
		if (!Sku.IsEmpty())
		{
			Skus.AddUnique(Sku);
		}
	};
	for (const FBharatStoreOffer& Offer : Packs)
	{
		Add(Offer.Id);
	}
	for (const FBharatStoreOffer& Offer : Vip)
	{
		Add(Offer.Id);
	}
	Add(StarterSku);
	Add(InPassSku);
	return Skus;
}

void UBharatStoreSubsystem::RefreshCatalog()
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	if (!Backend)
	{
		return;
	}
	Backend->CallRpc(TEXT("store_catalog"), MakeShared<FJsonObject>(), FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		if (!Result.bOk || !Result.Payload.IsValid())
		{
			UE_LOG(LogBharatLiveOps, Warning, TEXT("store_catalog failed: %s"), *Result.Reason);
			return;
		}
		// Nakama's full list replaces the saved one, which may belong to another account on this phone.
		TArray<FString> AllOwned;
		if (Result.Payload->TryGetStringArrayField(TEXT("owned"), AllOwned))
		{
			OwnedCosmetics = MoveTemp(AllOwned);
			Persist();
		}
		ParseCatalog(*Result.Payload, GoldPacks, Cosmetics, VipTiers, StarterPack, bStarterOffered, ActiveVipSku);
		if (const TSharedPtr<FJsonObject> PassObject = BharatBackendJson::GetObject(*Result.Payload, TEXT("pass")))
		{
			PassSku = BharatBackendJson::GetString(*PassObject, TEXT("sku"));
			PassPriceInr = static_cast<int32>(BharatBackendJson::GetInt64(*PassObject, TEXT("price_inr")));
			Pass.Season = static_cast<int32>(BharatBackendJson::GetInt64(*PassObject, TEXT("season")));
			Pass.bPremium = BharatBackendJson::GetBool(*PassObject, TEXT("premium"));
			Pass.Tiers = static_cast<int32>(BharatBackendJson::GetInt64(*PassObject, TEXT("tiers"), 50));
		}
		if (const TSharedPtr<FJsonObject> Rotation = BharatBackendJson::GetObject(*Result.Payload, TEXT("rotation")))
		{
			RotationEndsUnix = BharatBackendJson::GetInt64(*Rotation, TEXT("ends_ms")) / 1000;
		}
		TArray<FString> OwnedNow;
		for (const FBharatStoreOffer& Item : Cosmetics)
		{
			if (Item.bOwned)
			{
				OwnedNow.Add(Item.Id);
			}
		}
		MergeOwned(OwnedNow);
		// Broadcasts OnStoreChanged.
		ApplyPlayPrices(PlayPrices);
		// Google's own prices, in the player's currency, replace the table prices when they arrive.
		if (UBharatBillingSubsystem* Billing = GetGameInstance()->GetSubsystem<UBharatBillingSubsystem>())
		{
			Billing->QueryPrices(CollectSkus(GoldPacks, VipTiers, StarterPack.Id, PassSku));
		}
	}));
}

void UBharatStoreSubsystem::RefreshPass()
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	if (!Backend)
	{
		return;
	}
	Backend->CallRpc(TEXT("pass_status"), MakeShared<FJsonObject>(), FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		const TSharedPtr<FJsonObject> PassObject = Result.bOk && Result.Payload.IsValid() ? BharatBackendJson::GetObject(*Result.Payload, TEXT("pass")) : nullptr;
		if (PassObject.IsValid() && ParsePass(*PassObject, Pass))
		{
			OnStoreChanged.Broadcast();
		}
	}));
}

void UBharatStoreSubsystem::BuyCosmetic(const FString& CosmeticId)
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	const FBharatStoreOffer* Offer = Cosmetics.FindByPredicate([&CosmeticId](const FBharatStoreOffer& Item) { return Item.Id == CosmeticId; });
	if (!Backend || !Offer || Offer->bOwned)
	{
		Done(TEXT("buy_cosmetic"), false, Offer ? TEXT("already_owned") : TEXT("not_in_rotation"));
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("cosmetic_id"), CosmeticId);
	Payload->SetStringField(TEXT("idempotency_key"), BharatNewIdempotencyKey());
	Backend->CallRpc(TEXT("store_buy_cosmetic"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this, CosmeticId](const FBharatRpcResult& Result)
	{
		if (Result.bOk)
		{
			TArray<FString> AllOwned;
			if (Result.Payload.IsValid() && Result.Payload->TryGetStringArrayField(TEXT("owned"), AllOwned))
			{
				MergeOwned(AllOwned);
			}
			for (FBharatStoreOffer& Item : Cosmetics)
			{
				Item.bOwned |= Item.Id == CosmeticId;
			}
			if (UBharatEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UBharatEconomySubsystem>())
			{
				Economy->RefreshWallet();
			}
			if (UBharatAnalyticsSubsystem* Analytics = GetGameInstance()->GetSubsystem<UBharatAnalyticsSubsystem>())
			{
				Analytics->LogEvent(TEXT("store_buy_cosmetic"), {{TEXT("item"), CosmeticId}});
			}
			OnStoreChanged.Broadcast();
		}
		Done(TEXT("buy_cosmetic"), Result.bOk, Result.Reason);
	}));
}

void UBharatStoreSubsystem::ClaimPassTier(int32 Tier, bool bPremiumTrack)
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	const bool bClaimed = (bPremiumTrack ? Pass.ClaimedPremium : Pass.ClaimedFree).Contains(Tier);
	if (!Backend || !bharat::rules::CanClaimPassTier(Tier, bPremiumTrack ? bharat::rules::EPassTrack::Premium : bharat::rules::EPassTrack::Free,
		Pass.ReachedTier, Pass.bPremium, bClaimed, Pass.Tiers))
	{
		Done(TEXT("pass_claim"), false, TEXT("not_claimable"));
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetNumberField(TEXT("tier"), Tier);
	Payload->SetStringField(TEXT("track"), bPremiumTrack ? TEXT("premium") : TEXT("free"));
	Backend->CallRpc(TEXT("pass_claim"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		const TSharedPtr<FJsonObject> PassObject = Result.bOk && Result.Payload.IsValid() ? BharatBackendJson::GetObject(*Result.Payload, TEXT("pass")) : nullptr;
		if (PassObject.IsValid())
		{
			ParsePass(*PassObject, Pass);
		}
		if (Result.bOk)
		{
			RefreshPass();
			if (UBharatEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UBharatEconomySubsystem>())
			{
				Economy->RefreshWallet();
			}
		}
		Done(TEXT("pass_claim"), Result.bOk, Result.Reason);
	}));
}

void UBharatStoreSubsystem::ClaimVipDaily()
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	if (!Backend || !IsVipActive())
	{
		Done(TEXT("vip_claim_daily"), false, TEXT("vip_inactive"));
		return;
	}
	Backend->CallRpc(TEXT("vip_claim_daily"), MakeShared<FJsonObject>(), FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		if (Result.bOk)
		{
			if (UBharatEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UBharatEconomySubsystem>())
			{
				Economy->RefreshWallet();
			}
		}
		Done(TEXT("vip_claim_daily"), Result.bOk, Result.Reason);
	}));
}

bool UBharatStoreSubsystem::ShouldShowStarterPack() const
{
	bharat::rules::FStarterPackState State;
	State.TotalPlaytimeSeconds = PlaytimeSeconds + static_cast<int64>(UnsavedPlaytime);
	State.LaunchCount = LaunchCount;
	State.bAlreadyPurchased = !bStarterOffered;
	return bStarterOffered && bharat::rules::IsStarterPackEligible(State);
}

TArray<FString> UBharatStoreSubsystem::GetCollections() const
{
	TArray<FString> Out;
	for (const FBharatStoreOffer& Offer : Cosmetics)
	{
		if (!Offer.Collection.IsEmpty())
		{
			Out.AddUnique(Offer.Collection);
		}
	}
	return Out;
}

void UBharatStoreSubsystem::ApplyPlayPrices(const TMap<FString, FString>& PricesBySku)
{
	if (&PricesBySku != &PlayPrices)
	{
		PlayPrices.Append(PricesBySku);
	}
	auto Apply = [this](TArray<FBharatStoreOffer>& Offers)
	{
		for (FBharatStoreOffer& Offer : Offers)
		{
			if (const FString* Price = PlayPrices.Find(Offer.Id))
			{
				Offer.PlayPrice = *Price;
			}
		}
	};
	Apply(GoldPacks);
	Apply(VipTiers);
	if (const FString* Price = PlayPrices.Find(StarterPack.Id))
	{
		StarterPack.PlayPrice = *Price;
	}
	OnStoreChanged.Broadcast();
}

void UBharatStoreSubsystem::Done(FName Action, bool bOk, const FString& Reason)
{
	OnActionDone.Broadcast(Action, bOk, Reason);
}
