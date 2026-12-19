// Copyright DABDABA. All rights reserved.

#include "LiveOps/DabdabaStoreSubsystem.h"

#include "LiveOps/DabdabaBillingSubsystem.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaBackendSubsystem.h"
#include "Backend/DabdabaBackendTypes.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Platform/DabdabaAnalyticsSubsystem.h"
#include "Rules/StoreRules.h"

namespace
{
	const TCHAR* StoreSlot = TEXT("DabdabaStore");

	FDabdabaStoreOffer OfferFromJson(const FJsonObject& Object, const TCHAR* Kind)
	{
		FDabdabaStoreOffer Offer;
		Offer.Id = DabdabaBackendJson::GetString(Object, TEXT("sku"), DabdabaBackendJson::GetString(Object, TEXT("id")));
		Offer.Kind = DabdabaBackendJson::GetString(Object, TEXT("kind"), Kind);
		Offer.DisplayName = DabdabaBackendJson::GetString(Object, TEXT("name"), Offer.Id);
		Offer.PriceInr = static_cast<int32>(DabdabaBackendJson::GetInt64(Object, TEXT("price_inr")));
		Offer.PriceGold = FCString::Strcmp(Kind, TEXT("cosmetic")) == 0 ? static_cast<int32>(DabdabaBackendJson::GetInt64(Object, TEXT("gold"))) : 0;
		Offer.GoldAmount = FCString::Strcmp(Kind, TEXT("cosmetic")) == 0 ? 0
			: static_cast<int32>(DabdabaBackendJson::GetInt64(Object, TEXT("gold")) + DabdabaBackendJson::GetInt64(Object, TEXT("first_purchase_bonus")));
		Offer.Collection = DabdabaBackendJson::GetString(Object, TEXT("collection"));
		Offer.bOwned = DabdabaBackendJson::GetBool(Object, TEXT("owned"));
		Offer.bFeatured = FCString::Strcmp(Kind, TEXT("cosmetic")) == 0;
		return Offer;
	}

	void ReadArray(const FJsonObject& Object, const FString& Field, const TCHAR* Kind, TArray<FDabdabaStoreOffer>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		if (Object.TryGetArrayField(Field, Array))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Array)
			{
				const TSharedPtr<FJsonObject>* Item = nullptr;
				if (Value.IsValid() && Value->TryGetObject(Item) && Item->IsValid())
				{
					FDabdabaStoreOffer Offer = OfferFromJson(**Item, Kind);
					if (!Offer.Id.IsEmpty())
					{
						Out.Add(MoveTemp(Offer));
					}
				}
			}
		}
	}
}

void UDabdabaStoreSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (const UDabdabaStoreSave* Saved = Cast<UDabdabaStoreSave>(UGameplayStatics::LoadGameFromSlot(StoreSlot, 0)))
	{
		LaunchCount = Saved->LaunchCount;
		PlaytimeSeconds = Saved->PlaytimeSeconds;
		OwnedCosmetics = Saved->OwnedCosmetics;
	}
	if (!IsRunningDedicatedServer())
	{
		++LaunchCount;
		Persist();
		PlaytimeHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UDabdabaStoreSubsystem::TickPlaytime), 1.f);
	}
#if DABDABA_WITH_DEBUG_COMMANDS
	DebugCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("Dabdaba.Store.Status"),
		TEXT("Dabdaba.Store.Status [refresh] - lists what the store shows and whether Google Play purchases work"),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			if (Args.Num() > 0 && Args[0] == TEXT("refresh"))
			{
				RefreshCatalog();
				RefreshPass();
			}
			const UDabdabaBillingSubsystem* Billing = GetGameInstance()->GetSubsystem<UDabdabaBillingSubsystem>();
			UE_LOG(LogDabdabaLiveOps, Display, TEXT("Store: %d cosmetics, %d gold packs, %d owned, pass tier %d of %d, VIP %s, billing %s, %d Play prices"),
				Cosmetics.Num(), GoldPacks.Num(), OwnedCosmetics.Num(), Pass.ReachedTier, Pass.Tiers, ActiveVipSku.IsEmpty() ? TEXT("none") : *ActiveVipSku,
				Billing && Billing->IsAvailable() ? TEXT("available") : TEXT("unavailable"), PlayPrices.Num());
		}));
#endif
}

void UDabdabaStoreSubsystem::Deinitialize()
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

bool UDabdabaStoreSubsystem::TickPlaytime(float DeltaSeconds)
{
	const UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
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

void UDabdabaStoreSubsystem::Persist() const
{
	UDabdabaStoreSave* Data = Cast<UDabdabaStoreSave>(UGameplayStatics::CreateSaveGameObject(UDabdabaStoreSave::StaticClass()));
	Data->LaunchCount = LaunchCount;
	Data->PlaytimeSeconds = PlaytimeSeconds + static_cast<int64>(UnsavedPlaytime);
	Data->OwnedCosmetics = OwnedCosmetics;
	UGameplayStatics::SaveGameToSlot(Data, StoreSlot, 0);
}

void UDabdabaStoreSubsystem::MergeOwned(const TArray<FString>& Ids)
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

bool UDabdabaStoreSubsystem::ParseCatalog(const FJsonObject& Payload, TArray<FDabdabaStoreOffer>& OutPacks, TArray<FDabdabaStoreOffer>& OutCosmetics,
	TArray<FDabdabaStoreOffer>& OutVip, FDabdabaStoreOffer& OutStarter, bool& bOutStarterOffered, FString& OutActiveVip)
{
	OutPacks.Reset();
	OutCosmetics.Reset();
	OutVip.Reset();
	ReadArray(Payload, TEXT("packs"), TEXT("gold_pack"), OutPacks);
	ReadArray(Payload, TEXT("cosmetics"), TEXT("cosmetic"), OutCosmetics);
	OutActiveVip.Reset();
	if (const TSharedPtr<FJsonObject> Vip = DabdabaBackendJson::GetObject(Payload, TEXT("vip")))
	{
		ReadArray(*Vip, TEXT("tiers"), TEXT("vip"), OutVip);
		if (const TSharedPtr<FJsonObject> Active = DabdabaBackendJson::GetObject(*Vip, TEXT("active")))
		{
			OutActiveVip = DabdabaBackendJson::GetString(*Active, TEXT("sku"));
		}
	}
	const TSharedPtr<FJsonObject> Starter = DabdabaBackendJson::GetObject(Payload, TEXT("starter_pack_offer"));
	bOutStarterOffered = Starter.IsValid();
	OutStarter = Starter.IsValid() ? OfferFromJson(*Starter, TEXT("starter_pack")) : FDabdabaStoreOffer();
	if (Starter.IsValid())
	{
		if (const TSharedPtr<FJsonObject> Contents = DabdabaBackendJson::GetObject(*Starter, TEXT("contents")))
		{
			OutStarter.GoldAmount = static_cast<int32>(DabdabaBackendJson::GetInt64(*Contents, TEXT("gold")));
		}
	}
	return Payload.HasField(TEXT("packs"));
}

bool UDabdabaStoreSubsystem::ParsePass(const FJsonObject& PassObject, FDabdabaPassStatus& OutPass)
{
	OutPass.Season = static_cast<int32>(DabdabaBackendJson::GetInt64(PassObject, TEXT("season")));
	OutPass.EndsUnixMs = DabdabaBackendJson::GetInt64(PassObject, TEXT("ends_ms"));
	OutPass.Tiers = static_cast<int32>(DabdabaBackendJson::GetInt64(PassObject, TEXT("tiers"), 50));
	OutPass.XpPerTier = static_cast<int32>(DabdabaBackendJson::GetInt64(PassObject, TEXT("xp_per_tier"), 1000));
	OutPass.Xp = DabdabaBackendJson::GetInt64(PassObject, TEXT("xp"));
	OutPass.bPremium = DabdabaBackendJson::GetBool(PassObject, TEXT("premium"));
	OutPass.ReachedTier = PassObject.HasField(TEXT("tier"))
		? static_cast<int32>(DabdabaBackendJson::GetInt64(PassObject, TEXT("tier")))
		: dabdaba::rules::PassTierForXp(OutPass.Xp, OutPass.XpPerTier, OutPass.Tiers);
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
				const int32 Tier = static_cast<int32>(DabdabaBackendJson::GetInt64(**Item, TEXT("tier")));
				(DabdabaBackendJson::GetString(**Item, TEXT("track")) == TEXT("premium") ? OutPass.ClaimedPremium : OutPass.ClaimedFree).AddUnique(Tier);
			}
		}
	}
	return OutPass.Tiers > 0;
}

TArray<FString> UDabdabaStoreSubsystem::CollectSkus(const TArray<FDabdabaStoreOffer>& Packs, const TArray<FDabdabaStoreOffer>& Vip, const FString& StarterSku, const FString& InPassSku)
{
	TArray<FString> Skus;
	auto Add = [&Skus](const FString& Sku)
	{
		if (!Sku.IsEmpty())
		{
			Skus.AddUnique(Sku);
		}
	};
	for (const FDabdabaStoreOffer& Offer : Packs)
	{
		Add(Offer.Id);
	}
	for (const FDabdabaStoreOffer& Offer : Vip)
	{
		Add(Offer.Id);
	}
	Add(StarterSku);
	Add(InPassSku);
	return Skus;
}

void UDabdabaStoreSubsystem::RefreshCatalog()
{
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	if (!Backend)
	{
		return;
	}
	Backend->CallRpc(TEXT("store_catalog"), MakeShared<FJsonObject>(), FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		if (!Result.bOk || !Result.Payload.IsValid())
		{
			UE_LOG(LogDabdabaLiveOps, Warning, TEXT("store_catalog failed: %s"), *Result.Reason);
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
		if (const TSharedPtr<FJsonObject> PassObject = DabdabaBackendJson::GetObject(*Result.Payload, TEXT("pass")))
		{
			PassSku = DabdabaBackendJson::GetString(*PassObject, TEXT("sku"));
			PassPriceInr = static_cast<int32>(DabdabaBackendJson::GetInt64(*PassObject, TEXT("price_inr")));
			Pass.Season = static_cast<int32>(DabdabaBackendJson::GetInt64(*PassObject, TEXT("season")));
			Pass.bPremium = DabdabaBackendJson::GetBool(*PassObject, TEXT("premium"));
			Pass.Tiers = static_cast<int32>(DabdabaBackendJson::GetInt64(*PassObject, TEXT("tiers"), 50));
		}
		if (const TSharedPtr<FJsonObject> Rotation = DabdabaBackendJson::GetObject(*Result.Payload, TEXT("rotation")))
		{
			RotationEndsUnix = DabdabaBackendJson::GetInt64(*Rotation, TEXT("ends_ms")) / 1000;
		}
		TArray<FString> OwnedNow;
		for (const FDabdabaStoreOffer& Item : Cosmetics)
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
		if (UDabdabaBillingSubsystem* Billing = GetGameInstance()->GetSubsystem<UDabdabaBillingSubsystem>())
		{
			Billing->QueryPrices(CollectSkus(GoldPacks, VipTiers, StarterPack.Id, PassSku));
		}
	}));
}

void UDabdabaStoreSubsystem::RefreshPass()
{
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	if (!Backend)
	{
		return;
	}
	Backend->CallRpc(TEXT("pass_status"), MakeShared<FJsonObject>(), FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		const TSharedPtr<FJsonObject> PassObject = Result.bOk && Result.Payload.IsValid() ? DabdabaBackendJson::GetObject(*Result.Payload, TEXT("pass")) : nullptr;
		if (PassObject.IsValid() && ParsePass(*PassObject, Pass))
		{
			OnStoreChanged.Broadcast();
		}
	}));
}

void UDabdabaStoreSubsystem::BuyCosmetic(const FString& CosmeticId)
{
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	const FDabdabaStoreOffer* Offer = Cosmetics.FindByPredicate([&CosmeticId](const FDabdabaStoreOffer& Item) { return Item.Id == CosmeticId; });
	if (!Backend || !Offer || Offer->bOwned)
	{
		Done(TEXT("buy_cosmetic"), false, Offer ? TEXT("already_owned") : TEXT("not_in_rotation"));
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("cosmetic_id"), CosmeticId);
	Payload->SetStringField(TEXT("idempotency_key"), DabdabaNewIdempotencyKey());
	Backend->CallRpc(TEXT("store_buy_cosmetic"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, CosmeticId](const FDabdabaRpcResult& Result)
	{
		if (Result.bOk)
		{
			TArray<FString> AllOwned;
			if (Result.Payload.IsValid() && Result.Payload->TryGetStringArrayField(TEXT("owned"), AllOwned))
			{
				MergeOwned(AllOwned);
			}
			for (FDabdabaStoreOffer& Item : Cosmetics)
			{
				Item.bOwned |= Item.Id == CosmeticId;
			}
			if (UDabdabaEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UDabdabaEconomySubsystem>())
			{
				Economy->RefreshWallet();
			}
			if (UDabdabaAnalyticsSubsystem* Analytics = GetGameInstance()->GetSubsystem<UDabdabaAnalyticsSubsystem>())
			{
				Analytics->LogEvent(TEXT("store_buy_cosmetic"), {{TEXT("item"), CosmeticId}});
			}
			OnStoreChanged.Broadcast();
		}
		Done(TEXT("buy_cosmetic"), Result.bOk, Result.Reason);
	}));
}

void UDabdabaStoreSubsystem::ClaimPassTier(int32 Tier, bool bPremiumTrack)
{
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	const bool bClaimed = (bPremiumTrack ? Pass.ClaimedPremium : Pass.ClaimedFree).Contains(Tier);
	if (!Backend || !dabdaba::rules::CanClaimPassTier(Tier, bPremiumTrack ? dabdaba::rules::EPassTrack::Premium : dabdaba::rules::EPassTrack::Free,
		Pass.ReachedTier, Pass.bPremium, bClaimed, Pass.Tiers))
	{
		Done(TEXT("pass_claim"), false, TEXT("not_claimable"));
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetNumberField(TEXT("tier"), Tier);
	Payload->SetStringField(TEXT("track"), bPremiumTrack ? TEXT("premium") : TEXT("free"));
	Backend->CallRpc(TEXT("pass_claim"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		const TSharedPtr<FJsonObject> PassObject = Result.bOk && Result.Payload.IsValid() ? DabdabaBackendJson::GetObject(*Result.Payload, TEXT("pass")) : nullptr;
		if (PassObject.IsValid())
		{
			ParsePass(*PassObject, Pass);
		}
		if (Result.bOk)
		{
			RefreshPass();
			if (UDabdabaEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UDabdabaEconomySubsystem>())
			{
				Economy->RefreshWallet();
			}
		}
		Done(TEXT("pass_claim"), Result.bOk, Result.Reason);
	}));
}

void UDabdabaStoreSubsystem::ClaimVipDaily()
{
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	if (!Backend || !IsVipActive())
	{
		Done(TEXT("vip_claim_daily"), false, TEXT("vip_inactive"));
		return;
	}
	Backend->CallRpc(TEXT("vip_claim_daily"), MakeShared<FJsonObject>(), FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		if (Result.bOk)
		{
			if (UDabdabaEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UDabdabaEconomySubsystem>())
			{
				Economy->RefreshWallet();
			}
		}
		Done(TEXT("vip_claim_daily"), Result.bOk, Result.Reason);
	}));
}

bool UDabdabaStoreSubsystem::ShouldShowStarterPack() const
{
	dabdaba::rules::FStarterPackState State;
	State.TotalPlaytimeSeconds = PlaytimeSeconds + static_cast<int64>(UnsavedPlaytime);
	State.LaunchCount = LaunchCount;
	State.bAlreadyPurchased = !bStarterOffered;
	return bStarterOffered && dabdaba::rules::IsStarterPackEligible(State);
}

TArray<FString> UDabdabaStoreSubsystem::GetCollections() const
{
	TArray<FString> Out;
	for (const FDabdabaStoreOffer& Offer : Cosmetics)
	{
		if (!Offer.Collection.IsEmpty())
		{
			Out.AddUnique(Offer.Collection);
		}
	}
	return Out;
}

void UDabdabaStoreSubsystem::ApplyPlayPrices(const TMap<FString, FString>& PricesBySku)
{
	if (&PricesBySku != &PlayPrices)
	{
		PlayPrices.Append(PricesBySku);
	}
	auto Apply = [this](TArray<FDabdabaStoreOffer>& Offers)
	{
		for (FDabdabaStoreOffer& Offer : Offers)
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

void UDabdabaStoreSubsystem::Done(FName Action, bool bOk, const FString& Reason)
{
	OnActionDone.Broadcast(Action, bOk, Reason);
}
