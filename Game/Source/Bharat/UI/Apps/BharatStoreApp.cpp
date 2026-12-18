// See BharatStoreApp.h.

#include "UI/Apps/BharatStoreApp.h"

#include "Economy/BharatEconomySubsystem.h"
#include "LiveOps/BharatLiveOpsSubsystem.h"
#include "LiveOps/BharatStoreSubsystem.h"
#include "UI/BharatUIManager.h"

namespace
{
	const TCHAR* const StoreKinds[] = { TEXT("outfit"), TEXT("vehicle_skin"), TEXT("emote"), TEXT("home_decor") };

	/** Google's price when it has arrived, else the table's rupee price. */
	FText MoneyPrice(const FBharatStoreOffer& Offer)
	{
		return Offer.PlayPrice.IsEmpty() ? BharatText::Rupees(Offer.PriceInr) : FText::FromString(Offer.PlayPrice);
	}
}

bool UBharatStoreApp::Shows(const FString& InTab, const FBharatStoreOffer& Offer)
{
	return InTab.IsEmpty() || Offer.Kind == InTab || Offer.Collection == InTab;
}

void UBharatStoreApp::OnShown()
{
	if (!Argument.IsEmpty())
	{
		Tab = Argument;
	}
	if (UBharatStoreSubsystem* Store = Sub<UBharatStoreSubsystem>())
	{
		Store->OnStoreChanged.AddUniqueDynamic(this, &UBharatStoreApp::HandleStore);
		Store->OnActionDone.AddUniqueDynamic(this, &UBharatStoreApp::HandleAction);
		Store->RefreshCatalog();
		Store->RefreshPass();
	}
	if (UBharatBillingSubsystem* Billing = Sub<UBharatBillingSubsystem>())
	{
		Billing->OnPurchaseFinished.AddUniqueDynamic(this, &UBharatStoreApp::HandlePurchase);
	}
	if (UBharatAdsSubsystem* Ads = Sub<UBharatAdsSubsystem>())
	{
		Ads->OnAdFinished.AddUniqueDynamic(this, &UBharatStoreApp::HandleAd);
	}
}

void UBharatStoreApp::OnClosed()
{
	if (UBharatStoreSubsystem* Store = Sub<UBharatStoreSubsystem>())
	{
		Store->OnStoreChanged.RemoveAll(this);
		Store->OnActionDone.RemoveAll(this);
	}
	if (UBharatBillingSubsystem* Billing = Sub<UBharatBillingSubsystem>())
	{
		Billing->OnPurchaseFinished.RemoveAll(this);
	}
	if (UBharatAdsSubsystem* Ads = Sub<UBharatAdsSubsystem>())
	{
		Ads->OnAdFinished.RemoveAll(this);
	}
}

void UBharatStoreApp::HandleStore()
{
	Redraw();
}

void UBharatStoreApp::HandleAction(FName, bool bOk, const FString& Reason)
{
	SetStatus(bOk ? BharatText::Get(TEXT("Store.Done")) : BharatText::Reason(Reason), !bOk);
	Redraw();
}

void UBharatStoreApp::HandlePurchase(const FString&, EBharatPurchaseOutcome Outcome, const FString& Reason)
{
	// The Gold arrives from Nakama after it has checked Google's receipt; the phone only shows the result.
	const FString Key = TEXT("Store.Purchase.") + StaticEnum<EBharatPurchaseOutcome>()->GetNameStringByValue(static_cast<int64>(Outcome));
	const bool bBad = Outcome == EBharatPurchaseOutcome::Failed || Outcome == EBharatPurchaseOutcome::Rejected;
	SetStatus(bBad && BharatText::Has(TEXT("Reason.") + Reason) ? BharatText::Reason(Reason) : BharatText::Get(Key), bBad);
	Redraw();
}

void UBharatStoreApp::HandleAd(FName, EBharatAdOutcome Outcome, const FString&)
{
	SetStatus(BharatText::Get(TEXT("Store.Ad.") + StaticEnum<EBharatAdOutcome>()->GetNameStringByValue(static_cast<int64>(Outcome))), Outcome != EBharatAdOutcome::Rewarded);
	Redraw();
}

void UBharatStoreApp::Purchase(const FString& Sku)
{
	if (UBharatBillingSubsystem* Billing = Sub<UBharatBillingSubsystem>(); Billing && !Billing->IsBusy())
	{
		Billing->Purchase(Sku);
		Redraw();
	}
}

UWidget* UBharatStoreApp::BuildHeader(const FBharatUI& UI)
{
	const UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>();
	return UI.Row({
		FBharatItem(UI.Text(BharatText::Gold(Economy ? Economy->GetWallet().Gold : 0), 16.f, EBharatUIColour::Gold, true), 0.f, HAlign_Right, VAlign_Center),
		UI.Button(BharatText::Get(TEXT("Store.GetGold")), [this]() { Tab = TEXT("gold"); Redraw(); }, EBharatButtonStyle::Gold) });
}

UWidget* UBharatStoreApp::BuildApp(const FBharatUI& UI)
{
	const UBharatStoreSubsystem* Store = Sub<UBharatStoreSubsystem>();
	if (!Store)
	{
		return UI.Space(1.f);
	}
	TArray<UWidget*> Pills;
	auto Pill = [this, &UI, &Pills](const FString& Id, const FText& Label)
	{
		Pills.Add(UI.Button(Label, [this, Id]() { Tab = Id; Redraw(); }, Tab == Id ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline));
	};
	Pill(FString(), BharatText::Get(TEXT("Store.All")));
	for (const FString& Collection : Store->GetCollections())
	{
		const FString Key = TEXT("Store.Collection.") + Collection;
		Pill(Collection, BharatText::Has(Key) ? BharatText::Get(Key) : FText::FromString(Collection));
	}
	for (const TCHAR* Kind : StoreKinds)
	{
		Pill(Kind, BharatText::Get(FString(TEXT("Store.Kind.")) + Kind));
	}
	Pill(TEXT("pass"), BharatText::Get(TEXT("Store.Pass")));
	Pill(TEXT("vip"), BharatText::Get(TEXT("Store.Vip")));
	Pill(TEXT("free"), BharatText::Get(TEXT("Store.Free")));
	UWidget* Body = Tab == TEXT("gold") ? BuildGold(UI) : Tab == TEXT("vip") ? BuildVip(UI) : Tab == TEXT("pass") ? BuildPass(UI) : Tab == TEXT("free") ? BuildFree(UI) : BuildCosmetics(UI);
	return UI.Row({
		FBharatItem(UI.Column({ UI.Scroll(UI.Wrap(Pills, 6.f), true), FBharatItem(MainScroll(UI, Body), 1.f) }), 1.f),
		UI.Sized(BuildPassPanel(UI), 220.f) }, 16.f);
}

UWidget* UBharatStoreApp::BuildCosmetics(const FBharatUI& UI)
{
	const UBharatStoreSubsystem* Store = Sub<UBharatStoreSubsystem>();
	const UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>();
	const int64 Gold = Economy ? Economy->GetWallet().Gold : 0;
	TArray<UWidget*> Cards;
	for (const FBharatStoreOffer& Offer : Store->GetCosmetics())
	{
		if (!Shows(Tab, Offer))
		{
			continue;
		}
		const FText Name = FText::FromString(Offer.DisplayName);
		const FString Id = Offer.Id;
		const int32 Price = Offer.PriceGold;
		UWidget* Action = Offer.bOwned ? static_cast<UWidget*>(UI.Section(BharatText::Get(TEXT("Store.Owned")), EBharatUIColour::Teal))
			: UI.Button(BharatText::Gold(Price), [this, Id, Name, Price, Gold]()
			{
				if (Price > Gold)
				{
					SetStatus(BharatText::Reason(TEXT("insufficient_funds")), true);
					Tab = TEXT("gold");
					Redraw();
					return;
				}
				Confirm(Name, BharatText::Format(TEXT("Store.Question"), BharatText::Gold(Price)), BharatText::Get(TEXT("Store.Buy")), [this, Id]()
				{
					if (UBharatStoreSubsystem* Each = Sub<UBharatStoreSubsystem>())
					{
						Each->BuyCosmetic(Id);
					}
				});
			});
		const FString KindKey = TEXT("Store.Kind.") + Offer.Kind;
		Cards.Add(UI.Sized(UI.Box(UI.Column({
			UI.Box(UI.Stack({ FBharatItem(UI.Icon(Offer.bFeatured ? EBharatShape::Star : EBharatShape::Diamond, EBharatUIColour::Faint, 30.f), 0.f, HAlign_Center, VAlign_Center) }), EBharatUIColour::PictureSlot, 8.f, FMargin(0.f, 24.f)),
			UI.Section(BharatText::Has(KindKey) ? BharatText::Get(KindKey) : FText::FromString(Offer.Kind)), UI.Para(Name, EBharatUIColour::Paper), Action }, 4.f)), 172.f));
	}
	if (Cards.Num() == 0)
	{
		return UI.Para(BharatText::Get(TEXT("Store.Empty")));
	}
	const UBharatLiveOpsSubsystem* LiveOps = Sub<UBharatLiveOpsSubsystem>();
	const int64 Left = LiveOps ? FMath::Max<int64>(0, Store->GetRotationEndsUnix() - LiveOps->GetNowUnix()) : 0;
	return UI.Column({ UI.Small(BharatText::Format(TEXT("Store.Rotation"), Left / 86400, Left % 86400 / 3600)), UI.Wrap(Cards, 10.f) });
}

UWidget* UBharatStoreApp::BuildGold(const FBharatUI& UI)
{
	const UBharatStoreSubsystem* Store = Sub<UBharatStoreSubsystem>();
	const UBharatBillingSubsystem* Billing = Sub<UBharatBillingSubsystem>();
	const bool bReady = Billing && Billing->IsAvailable() && !Billing->IsBusy();
	// Gold is named for what it is before any button that takes real money.
	TArray<FBharatItem> Rows = { UI.Para(BharatText::Get(TEXT("Store.GoldHelp"))) };
	auto Row = [this, &UI, &Rows, bReady](const FBharatStoreOffer& Offer, const FText& Name, const FText& Under)
	{
		const FString Sku = Offer.Id;
		Rows.Add(UI.Box(UI.Row({ FBharatItem(UI.Column({ UI.Text(Name, 16.f, EBharatUIColour::Gold, true), UI.Small(Under) }, 2.f), 1.f),
			FBharatItem(UI.Button(MoneyPrice(Offer), [this, Sku]() { Purchase(Sku); }, EBharatButtonStyle::Gold, 44.f, bReady), 0.f, HAlign_Right, VAlign_Center) })));
	};
	if (Store->ShouldShowStarterPack())
	{
		const FBharatStoreOffer& Starter = Store->GetStarterPack();
		Row(Starter, BharatText::Get(TEXT("Store.Starter")), BharatText::Format(TEXT("Store.StarterNote"), BharatText::Gold(Starter.GoldAmount)));
	}
	for (const FBharatStoreOffer& Offer : Store->GetGoldPacks())
	{
		Row(Offer, BharatText::Gold(Offer.GoldAmount), BharatText::Get(TEXT("Store.GoldNote")));
	}
	if (!Billing || !Billing->IsAvailable())
	{
		Rows.Add(UI.Para(BharatText::Reason(TEXT("billing_unavailable")), EBharatUIColour::Saffron));
	}
	Rows.Add(UI.Button(BharatText::Get(TEXT("Store.Restore")), [this]()
	{
		if (UBharatBillingSubsystem* Each = Sub<UBharatBillingSubsystem>())
		{
			Each->RestorePurchases();
			SetStatus(BharatText::Get(TEXT("Store.Restoring")), false);
		}
	}));
	return UI.Column(Rows);
}

UWidget* UBharatStoreApp::BuildVip(const FBharatUI& UI)
{
	const UBharatStoreSubsystem* Store = Sub<UBharatStoreSubsystem>();
	const UBharatBillingSubsystem* Billing = Sub<UBharatBillingSubsystem>();
	const bool bReady = Billing && Billing->IsAvailable() && !Billing->IsBusy();
	TArray<FBharatItem> Rows = { UI.Para(BharatText::Get(TEXT("Store.VipHelp"))) };
	if (Store->IsVipActive())
	{
		Rows.Add(UI.Button(BharatText::Get(TEXT("Store.VipClaim")), [this]()
		{
			if (UBharatStoreSubsystem* Each = Sub<UBharatStoreSubsystem>())
			{
				Each->ClaimVipDaily();
			}
		}, EBharatButtonStyle::Gold));
	}
	for (const FBharatStoreOffer& Offer : Store->GetVipTiers())
	{
		const FString Sku = Offer.Id;
		const FString Key = TEXT("Store.VipTier.") + Sku;
		Rows.Add(UI.Box(UI.Row({ FBharatItem(UI.Text(BharatText::Has(Key) ? BharatText::Get(Key) : FText::FromString(Offer.DisplayName.IsEmpty() ? Sku : Offer.DisplayName), 16.f, EBharatUIColour::Gold, true), 1.f, HAlign_Fill, VAlign_Center),
			UI.Button(MoneyPrice(Offer), [this, Sku]() { Purchase(Sku); }, EBharatButtonStyle::Gold, 44.f, bReady) })));
	}
	return UI.Column(Rows);
}

UWidget* UBharatStoreApp::BuildPass(const FBharatUI& UI)
{
	const FBharatPassStatus& Pass = Sub<UBharatStoreSubsystem>()->GetPass();
	TArray<FBharatItem> Rows = { UI.Para(BharatText::Get(TEXT("Store.PassHelp"))) };
	for (int32 Tier = 1; Tier <= Pass.Tiers; ++Tier)
	{
		const bool bReached = Tier <= Pass.ReachedTier;
		auto Claim = [this, &UI, Tier, bReached](bool bPremium, bool bClaimed, bool bAllowed)
		{
			const TCHAR* Key = bClaimed ? TEXT("Store.Claimed") : bPremium ? TEXT("Store.ClaimPremium") : TEXT("Store.ClaimFree");
			return UI.Button(BharatText::Get(Key), [this, Tier, bPremium]()
			{
				if (UBharatStoreSubsystem* Each = Sub<UBharatStoreSubsystem>())
				{
					Each->ClaimPassTier(Tier, bPremium);
				}
			}, EBharatButtonStyle::Outline, 44.f, bReached && bAllowed && !bClaimed);
		};
		Rows.Add(UI.Row({ FBharatItem(UI.Text(BharatText::Format(TEXT("Store.Tier"), Tier), 15.f, bReached ? EBharatUIColour::Paper : EBharatUIColour::Faint, true), 1.f, HAlign_Fill, VAlign_Center),
			Claim(false, Pass.ClaimedFree.Contains(Tier), true), Claim(true, Pass.ClaimedPremium.Contains(Tier), Pass.bPremium) }));
	}
	return UI.Column(Rows, 4.f);
}

UWidget* UBharatStoreApp::BuildFree(const FBharatUI& UI)
{
	const UBharatAdsSubsystem* Ads = Sub<UBharatAdsSubsystem>();
	const int32 Left = Ads ? Ads->GetAdsRemainingToday() : 0;
	TArray<FBharatItem> Rows = { UI.Para(BharatText::Format(TEXT("Store.AdsHelp"), Left)) };
	for (const TCHAR* Reward : { TEXT("double_tips"), TEXT("fuel_topup"), TEXT("skip_jail_minute") })
	{
		const FName Id(Reward);
		Rows.Add(UI.Button(BharatText::Get(TEXT("Store.AdReward.") + Id.ToString()), [this, Id]()
		{
			if (UBharatAdsSubsystem* Each = Sub<UBharatAdsSubsystem>())
			{
				Each->WatchAdForReward(Id);
			}
		}, EBharatButtonStyle::Outline, 44.f, Left > 0 && Ads && !Ads->IsBusy()));
	}
	return UI.Column(Rows);
}

UWidget* UBharatStoreApp::BuildPassPanel(const FBharatUI& UI)
{
	const UBharatStoreSubsystem* Store = Sub<UBharatStoreSubsystem>();
	const UBharatBillingSubsystem* Billing = Sub<UBharatBillingSubsystem>();
	const FBharatPassStatus& Pass = Store->GetPass();
	FBharatEventOccurrence Season;
	const UBharatLiveOpsSubsystem* LiveOps = Sub<UBharatLiveOpsSubsystem>();
	const bool bSeason = LiveOps && LiveOps->GetCurrentSeason(LiveOps->GetNowUnix(), Season);
	const int32 PassTiers = FMath::Max(1, Pass.Tiers);
	TArray<FBharatItem> Rows = {
		UI.Section(BharatText::Format(TEXT("Store.Season"), Pass.Season, bSeason ? FText::FromString(Season.DisplayName) : FText::GetEmpty())),
		UI.Heading(BharatText::Get(TEXT("Store.PassTitle")), 28.f),
		UI.Para(BharatText::Get(TEXT("Store.PassText")), EBharatUIColour::Paper),
		UI.Bar(static_cast<float>(Pass.ReachedTier) / PassTiers, EBharatUIColour::Saffron),
		UI.Small(BharatText::Format(TEXT("Store.TierOf"), Pass.ReachedTier, PassTiers), EBharatUIColour::Paper, true) };
	if (!Pass.bPremium && !Store->GetPassSku().IsEmpty())
	{
		FBharatStoreOffer Offer;
		Offer.Id = Store->GetPassSku();
		Offer.PriceInr = Store->GetPassPriceInr();
		Offer.PlayPrice = Store->GetPassPlayPrice();
		const FString Sku = Offer.Id;
		Rows.Add(UI.Button(BharatText::Format(TEXT("Store.UnlockPass"), MoneyPrice(Offer)), [this, Sku]() { Purchase(Sku); }, EBharatButtonStyle::Primary, 44.f, Billing && Billing->IsAvailable() && !Billing->IsBusy()));
	}
	return UI.Box(UI.Scroll(UI.Column(Rows)), EBharatUIColour::Violet, 12.f, FMargin(14.f));
}
