// See DabdabaStoreApp.h.

#include "UI/Apps/DabdabaStoreApp.h"

#include "Economy/DabdabaEconomySubsystem.h"
#include "LiveOps/DabdabaLiveOpsSubsystem.h"
#include "LiveOps/DabdabaStoreSubsystem.h"
#include "UI/DabdabaUIManager.h"

namespace
{
	const TCHAR* const StoreKinds[] = { TEXT("outfit"), TEXT("vehicle_skin"), TEXT("emote"), TEXT("home_decor") };

	/** Google's price when it has arrived, else the table's rupee price. */
	FText MoneyPrice(const FDabdabaStoreOffer& Offer)
	{
		return Offer.PlayPrice.IsEmpty() ? DabdabaText::Rupees(Offer.PriceInr) : FText::FromString(Offer.PlayPrice);
	}
}

bool UDabdabaStoreApp::Shows(const FString& InTab, const FDabdabaStoreOffer& Offer)
{
	return InTab.IsEmpty() || Offer.Kind == InTab || Offer.Collection == InTab;
}

void UDabdabaStoreApp::OnShown()
{
	if (!Argument.IsEmpty())
	{
		Tab = Argument;
	}
	if (UDabdabaStoreSubsystem* Store = Sub<UDabdabaStoreSubsystem>())
	{
		Store->OnStoreChanged.AddUniqueDynamic(this, &UDabdabaStoreApp::HandleStore);
		Store->OnActionDone.AddUniqueDynamic(this, &UDabdabaStoreApp::HandleAction);
		Store->RefreshCatalog();
		Store->RefreshPass();
	}
	if (UDabdabaBillingSubsystem* Billing = Sub<UDabdabaBillingSubsystem>())
	{
		Billing->OnPurchaseFinished.AddUniqueDynamic(this, &UDabdabaStoreApp::HandlePurchase);
	}
	if (UDabdabaAdsSubsystem* Ads = Sub<UDabdabaAdsSubsystem>())
	{
		Ads->OnAdFinished.AddUniqueDynamic(this, &UDabdabaStoreApp::HandleAd);
	}
}

void UDabdabaStoreApp::OnClosed()
{
	if (UDabdabaStoreSubsystem* Store = Sub<UDabdabaStoreSubsystem>())
	{
		Store->OnStoreChanged.RemoveAll(this);
		Store->OnActionDone.RemoveAll(this);
	}
	if (UDabdabaBillingSubsystem* Billing = Sub<UDabdabaBillingSubsystem>())
	{
		Billing->OnPurchaseFinished.RemoveAll(this);
	}
	if (UDabdabaAdsSubsystem* Ads = Sub<UDabdabaAdsSubsystem>())
	{
		Ads->OnAdFinished.RemoveAll(this);
	}
}

void UDabdabaStoreApp::HandleStore()
{
	Redraw();
}

void UDabdabaStoreApp::HandleAction(FName, bool bOk, const FString& Reason)
{
	SetStatus(bOk ? DabdabaText::Get(TEXT("Store.Done")) : DabdabaText::Reason(Reason), !bOk);
	Redraw();
}

void UDabdabaStoreApp::HandlePurchase(const FString&, EDabdabaPurchaseOutcome Outcome, const FString& Reason)
{
	// The Gold arrives from Nakama after it has checked Google's receipt; the phone only shows the result.
	const FString Key = TEXT("Store.Purchase.") + StaticEnum<EDabdabaPurchaseOutcome>()->GetNameStringByValue(static_cast<int64>(Outcome));
	const bool bBad = Outcome == EDabdabaPurchaseOutcome::Failed || Outcome == EDabdabaPurchaseOutcome::Rejected;
	SetStatus(bBad && DabdabaText::Has(TEXT("Reason.") + Reason) ? DabdabaText::Reason(Reason) : DabdabaText::Get(Key), bBad);
	Redraw();
}

void UDabdabaStoreApp::HandleAd(FName, EDabdabaAdOutcome Outcome, const FString&)
{
	SetStatus(DabdabaText::Get(TEXT("Store.Ad.") + StaticEnum<EDabdabaAdOutcome>()->GetNameStringByValue(static_cast<int64>(Outcome))), Outcome != EDabdabaAdOutcome::Rewarded);
	Redraw();
}

void UDabdabaStoreApp::Purchase(const FString& Sku)
{
	if (UDabdabaBillingSubsystem* Billing = Sub<UDabdabaBillingSubsystem>(); Billing && !Billing->IsBusy())
	{
		Billing->Purchase(Sku);
		Redraw();
	}
}

UWidget* UDabdabaStoreApp::BuildHeader(const FDabdabaUI& UI)
{
	const UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>();
	return UI.Row({
		FDabdabaItem(UI.Text(DabdabaText::Gold(Economy ? Economy->GetWallet().Gold : 0), 16.f, EDabdabaUIColour::Gold, true), 0.f, HAlign_Right, VAlign_Center),
		UI.Button(DabdabaText::Get(TEXT("Store.GetGold")), [this]() { Tab = TEXT("gold"); Redraw(); }, EDabdabaButtonStyle::Gold) });
}

UWidget* UDabdabaStoreApp::BuildApp(const FDabdabaUI& UI)
{
	const UDabdabaStoreSubsystem* Store = Sub<UDabdabaStoreSubsystem>();
	if (!Store)
	{
		return UI.Space(1.f);
	}
	TArray<UWidget*> Pills;
	auto Pill = [this, &UI, &Pills](const FString& Id, const FText& Label)
	{
		Pills.Add(UI.Button(Label, [this, Id]() { Tab = Id; Redraw(); }, Tab == Id ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline));
	};
	Pill(FString(), DabdabaText::Get(TEXT("Store.All")));
	for (const FString& Collection : Store->GetCollections())
	{
		const FString Key = TEXT("Store.Collection.") + Collection;
		Pill(Collection, DabdabaText::Has(Key) ? DabdabaText::Get(Key) : FText::FromString(Collection));
	}
	for (const TCHAR* Kind : StoreKinds)
	{
		Pill(Kind, DabdabaText::Get(FString(TEXT("Store.Kind.")) + Kind));
	}
	Pill(TEXT("pass"), DabdabaText::Get(TEXT("Store.Pass")));
	Pill(TEXT("vip"), DabdabaText::Get(TEXT("Store.Vip")));
	const UDabdabaAdsSubsystem* Ads = Sub<UDabdabaAdsSubsystem>();
	const bool bAds = Ads && Ads->IsEnabled();
	if (bAds)
	{
		Pill(TEXT("free"), DabdabaText::Get(TEXT("Store.Free")));
	}
	UWidget* Body = Tab == TEXT("gold") ? BuildGold(UI) : Tab == TEXT("vip") ? BuildVip(UI) : Tab == TEXT("pass") ? BuildPass(UI) : bAds && Tab == TEXT("free") ? BuildFree(UI) : BuildCosmetics(UI);
	return UI.Row({
		FDabdabaItem(UI.Column({ UI.Scroll(UI.Wrap(Pills, 6.f), true), FDabdabaItem(MainScroll(UI, Body), 1.f) }), 1.f),
		UI.Sized(BuildPassPanel(UI), 220.f) }, 16.f);
}

UWidget* UDabdabaStoreApp::BuildCosmetics(const FDabdabaUI& UI)
{
	const UDabdabaStoreSubsystem* Store = Sub<UDabdabaStoreSubsystem>();
	const UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>();
	const int64 Gold = Economy ? Economy->GetWallet().Gold : 0;
	TArray<UWidget*> Cards;
	for (const FDabdabaStoreOffer& Offer : Store->GetCosmetics())
	{
		if (!Shows(Tab, Offer))
		{
			continue;
		}
		const FText Name = FText::FromString(Offer.DisplayName);
		const FString Id = Offer.Id;
		const int32 Price = Offer.PriceGold;
		UWidget* Action = Offer.bOwned ? static_cast<UWidget*>(UI.Section(DabdabaText::Get(TEXT("Store.Owned")), EDabdabaUIColour::Teal))
			: UI.Button(DabdabaText::Gold(Price), [this, Id, Name, Price, Gold]()
			{
				if (Price > Gold)
				{
					SetStatus(DabdabaText::Reason(TEXT("insufficient_funds")), true);
					Tab = TEXT("gold");
					Redraw();
					return;
				}
				Confirm(Name, DabdabaText::Format(TEXT("Store.Question"), DabdabaText::Gold(Price)), DabdabaText::Get(TEXT("Store.Buy")), [this, Id]()
				{
					if (UDabdabaStoreSubsystem* Each = Sub<UDabdabaStoreSubsystem>())
					{
						Each->BuyCosmetic(Id);
					}
				});
			});
		const FString KindKey = TEXT("Store.Kind.") + Offer.Kind;
		Cards.Add(UI.Sized(UI.Box(UI.Column({
			UI.Box(UI.Stack({ FDabdabaItem(UI.Icon(Offer.bFeatured ? EDabdabaShape::Star : EDabdabaShape::Diamond, EDabdabaUIColour::Faint, 30.f), 0.f, HAlign_Center, VAlign_Center) }), EDabdabaUIColour::PictureSlot, 8.f, FMargin(0.f, 24.f)),
			UI.Section(DabdabaText::Has(KindKey) ? DabdabaText::Get(KindKey) : FText::FromString(Offer.Kind)), UI.Para(Name, EDabdabaUIColour::Paper), Action }, 4.f)), 172.f));
	}
	if (Cards.Num() == 0)
	{
		return UI.Para(DabdabaText::Get(TEXT("Store.Empty")));
	}
	const UDabdabaLiveOpsSubsystem* LiveOps = Sub<UDabdabaLiveOpsSubsystem>();
	const int64 Left = LiveOps ? FMath::Max<int64>(0, Store->GetRotationEndsUnix() - LiveOps->GetNowUnix()) : 0;
	return UI.Column({ UI.Small(DabdabaText::Format(TEXT("Store.Rotation"), Left / 86400, Left % 86400 / 3600)), UI.Wrap(Cards, 10.f) });
}

UWidget* UDabdabaStoreApp::BuildGold(const FDabdabaUI& UI)
{
	const UDabdabaStoreSubsystem* Store = Sub<UDabdabaStoreSubsystem>();
	const UDabdabaBillingSubsystem* Billing = Sub<UDabdabaBillingSubsystem>();
	const bool bReady = Billing && Billing->IsAvailable() && !Billing->IsBusy();
	// Gold is named for what it is before any button that takes real money.
	TArray<FDabdabaItem> Rows = { UI.Para(DabdabaText::Get(TEXT("Store.GoldHelp"))) };
	auto Row = [this, &UI, &Rows, bReady](const FDabdabaStoreOffer& Offer, const FText& Name, const FText& Under)
	{
		const FString Sku = Offer.Id;
		Rows.Add(UI.Box(UI.Row({ FDabdabaItem(UI.Column({ UI.Text(Name, 16.f, EDabdabaUIColour::Gold, true), UI.Small(Under) }, 2.f), 1.f),
			FDabdabaItem(UI.Button(MoneyPrice(Offer), [this, Sku]() { Purchase(Sku); }, EDabdabaButtonStyle::Gold, 44.f, bReady), 0.f, HAlign_Right, VAlign_Center) })));
	};
	if (Store->ShouldShowStarterPack())
	{
		const FDabdabaStoreOffer& Starter = Store->GetStarterPack();
		Row(Starter, DabdabaText::Get(TEXT("Store.Starter")), DabdabaText::Format(TEXT("Store.StarterNote"), DabdabaText::Gold(Starter.GoldAmount)));
	}
	for (const FDabdabaStoreOffer& Offer : Store->GetGoldPacks())
	{
		Row(Offer, DabdabaText::Gold(Offer.GoldAmount), DabdabaText::Get(TEXT("Store.GoldNote")));
	}
	if (!Billing || !Billing->IsAvailable())
	{
		Rows.Add(UI.Para(DabdabaText::Reason(TEXT("billing_unavailable")), EDabdabaUIColour::Saffron));
	}
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Store.Restore")), [this]()
	{
		if (UDabdabaBillingSubsystem* Each = Sub<UDabdabaBillingSubsystem>())
		{
			Each->RestorePurchases();
			SetStatus(DabdabaText::Get(TEXT("Store.Restoring")), false);
		}
	}));
	return UI.Column(Rows);
}

UWidget* UDabdabaStoreApp::BuildVip(const FDabdabaUI& UI)
{
	const UDabdabaStoreSubsystem* Store = Sub<UDabdabaStoreSubsystem>();
	const UDabdabaBillingSubsystem* Billing = Sub<UDabdabaBillingSubsystem>();
	const bool bReady = Billing && Billing->IsAvailable() && !Billing->IsBusy();
	TArray<FDabdabaItem> Rows = { UI.Para(DabdabaText::Get(TEXT("Store.VipHelp"))) };
	if (Store->IsVipActive())
	{
		Rows.Add(UI.Button(DabdabaText::Get(TEXT("Store.VipClaim")), [this]()
		{
			if (UDabdabaStoreSubsystem* Each = Sub<UDabdabaStoreSubsystem>())
			{
				Each->ClaimVipDaily();
			}
		}, EDabdabaButtonStyle::Gold));
	}
	for (const FDabdabaStoreOffer& Offer : Store->GetVipTiers())
	{
		const FString Sku = Offer.Id;
		const FString Key = TEXT("Store.VipTier.") + Sku;
		Rows.Add(UI.Box(UI.Row({ FDabdabaItem(UI.Text(DabdabaText::Has(Key) ? DabdabaText::Get(Key) : FText::FromString(Offer.DisplayName.IsEmpty() ? Sku : Offer.DisplayName), 16.f, EDabdabaUIColour::Gold, true), 1.f, HAlign_Fill, VAlign_Center),
			UI.Button(MoneyPrice(Offer), [this, Sku]() { Purchase(Sku); }, EDabdabaButtonStyle::Gold, 44.f, bReady) })));
	}
	return UI.Column(Rows);
}

UWidget* UDabdabaStoreApp::BuildPass(const FDabdabaUI& UI)
{
	const FDabdabaPassStatus& Pass = Sub<UDabdabaStoreSubsystem>()->GetPass();
	TArray<FDabdabaItem> Rows = { UI.Para(DabdabaText::Get(TEXT("Store.PassHelp"))) };
	for (int32 Tier = 1; Tier <= Pass.Tiers; ++Tier)
	{
		const bool bReached = Tier <= Pass.ReachedTier;
		auto Claim = [this, &UI, Tier, bReached](bool bPremium, bool bClaimed, bool bAllowed)
		{
			const TCHAR* Key = bClaimed ? TEXT("Store.Claimed") : bPremium ? TEXT("Store.ClaimPremium") : TEXT("Store.ClaimFree");
			return UI.Button(DabdabaText::Get(Key), [this, Tier, bPremium]()
			{
				if (UDabdabaStoreSubsystem* Each = Sub<UDabdabaStoreSubsystem>())
				{
					Each->ClaimPassTier(Tier, bPremium);
				}
			}, EDabdabaButtonStyle::Outline, 44.f, bReached && bAllowed && !bClaimed);
		};
		Rows.Add(UI.Row({ FDabdabaItem(UI.Text(DabdabaText::Format(TEXT("Store.Tier"), Tier), 15.f, bReached ? EDabdabaUIColour::Paper : EDabdabaUIColour::Faint, true), 1.f, HAlign_Fill, VAlign_Center),
			Claim(false, Pass.ClaimedFree.Contains(Tier), true), Claim(true, Pass.ClaimedPremium.Contains(Tier), Pass.bPremium) }));
	}
	return UI.Column(Rows, 4.f);
}

UWidget* UDabdabaStoreApp::BuildFree(const FDabdabaUI& UI)
{
	const UDabdabaAdsSubsystem* Ads = Sub<UDabdabaAdsSubsystem>();
	const int32 Left = Ads ? Ads->GetAdsRemainingToday() : 0;
	TArray<FDabdabaItem> Rows = { UI.Para(DabdabaText::Format(TEXT("Store.AdsHelp"), Left)) };
	for (const TCHAR* Reward : { TEXT("double_tips"), TEXT("fuel_topup"), TEXT("skip_jail_minute") })
	{
		const FName Id(Reward);
		Rows.Add(UI.Button(DabdabaText::Get(TEXT("Store.AdReward.") + Id.ToString()), [this, Id]()
		{
			if (UDabdabaAdsSubsystem* Each = Sub<UDabdabaAdsSubsystem>())
			{
				Each->WatchAdForReward(Id);
			}
		}, EDabdabaButtonStyle::Outline, 44.f, Left > 0 && Ads && !Ads->IsBusy()));
	}
	return UI.Column(Rows);
}

UWidget* UDabdabaStoreApp::BuildPassPanel(const FDabdabaUI& UI)
{
	const UDabdabaStoreSubsystem* Store = Sub<UDabdabaStoreSubsystem>();
	const UDabdabaBillingSubsystem* Billing = Sub<UDabdabaBillingSubsystem>();
	const FDabdabaPassStatus& Pass = Store->GetPass();
	FDabdabaEventOccurrence Season;
	const UDabdabaLiveOpsSubsystem* LiveOps = Sub<UDabdabaLiveOpsSubsystem>();
	const bool bSeason = LiveOps && LiveOps->GetCurrentSeason(LiveOps->GetNowUnix(), Season);
	const int32 PassTiers = FMath::Max(1, Pass.Tiers);
	TArray<FDabdabaItem> Rows = {
		UI.Section(DabdabaText::Format(TEXT("Store.Season"), Pass.Season, bSeason ? FText::FromString(Season.DisplayName) : FText::GetEmpty())),
		UI.Heading(DabdabaText::Get(TEXT("Store.PassTitle")), 28.f),
		UI.Para(DabdabaText::Get(TEXT("Store.PassText")), EDabdabaUIColour::Paper),
		UI.Bar(static_cast<float>(Pass.ReachedTier) / PassTiers, EDabdabaUIColour::Saffron),
		UI.Small(DabdabaText::Format(TEXT("Store.TierOf"), Pass.ReachedTier, PassTiers), EDabdabaUIColour::Paper, true) };
	if (!Pass.bPremium && !Store->GetPassSku().IsEmpty())
	{
		FDabdabaStoreOffer Offer;
		Offer.Id = Store->GetPassSku();
		Offer.PriceInr = Store->GetPassPriceInr();
		Offer.PlayPrice = Store->GetPassPlayPrice();
		const FString Sku = Offer.Id;
		Rows.Add(UI.Button(DabdabaText::Format(TEXT("Store.UnlockPass"), MoneyPrice(Offer)), [this, Sku]() { Purchase(Sku); }, EDabdabaButtonStyle::Primary, 44.f, Billing && Billing->IsAvailable() && !Billing->IsBusy()));
	}
	return UI.Box(UI.Scroll(UI.Column(Rows)), EDabdabaUIColour::Violet, 12.f, FMargin(14.f));
}
