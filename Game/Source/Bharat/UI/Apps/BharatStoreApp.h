// The store: cosmetics for Gold, Gold packs, the season pass, VIP and rewarded ads. Looks only, nothing random.

#pragma once

#include "CoreMinimal.h"
#include "LiveOps/BharatBillingSubsystem.h"
#include "LiveOps/BharatLiveOpsTypes.h"
#include "Platform/BharatAdsSubsystem.h"
#include "UI/BharatScreen.h"
#include "BharatStoreApp.generated.h"

UCLASS()
class BHARAT_API UBharatStoreApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	virtual void OnClosed() override;
	/** Tabs: a collection id, a cosmetic kind, or "gold" / "vip" / "pass" / "free". */
	static bool Shows(const FString& InTab, const FBharatStoreOffer& Offer);

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual UWidget* BuildHeader(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Store"); }

private:
	UWidget* BuildCosmetics(const FBharatUI& UI);
	UWidget* BuildGold(const FBharatUI& UI);
	UWidget* BuildVip(const FBharatUI& UI);
	UWidget* BuildPass(const FBharatUI& UI);
	UWidget* BuildFree(const FBharatUI& UI);
	UWidget* BuildPassPanel(const FBharatUI& UI);
	void Purchase(const FString& Sku);

	UFUNCTION() void HandleStore();
	UFUNCTION() void HandleAction(FName Action, bool bOk, const FString& Reason);
	UFUNCTION() void HandlePurchase(const FString& Sku, EBharatPurchaseOutcome Outcome, const FString& Reason);
	UFUNCTION() void HandleAd(FName RewardId, EBharatAdOutcome Outcome, const FString& Detail);

	FString Tab;
};
