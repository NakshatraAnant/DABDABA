// The store: cosmetics for Gold, Gold packs, the season pass, VIP and rewarded ads. Looks only, nothing random.

#pragma once

#include "CoreMinimal.h"
#include "LiveOps/DabdabaBillingSubsystem.h"
#include "LiveOps/DabdabaLiveOpsTypes.h"
#include "Platform/DabdabaAdsSubsystem.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaStoreApp.generated.h"

UCLASS()
class DABDABA_API UDabdabaStoreApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	virtual void OnClosed() override;
	/** Tabs: a collection id, a cosmetic kind, or "gold" / "vip" / "pass" / "free". */
	static bool Shows(const FString& InTab, const FDabdabaStoreOffer& Offer);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual UWidget* BuildHeader(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Store"); }

private:
	UWidget* BuildCosmetics(const FDabdabaUI& UI);
	UWidget* BuildGold(const FDabdabaUI& UI);
	UWidget* BuildVip(const FDabdabaUI& UI);
	UWidget* BuildPass(const FDabdabaUI& UI);
	UWidget* BuildFree(const FDabdabaUI& UI);
	UWidget* BuildPassPanel(const FDabdabaUI& UI);
	void Purchase(const FString& Sku);

	UFUNCTION() void HandleStore();
	UFUNCTION() void HandleAction(FName Action, bool bOk, const FString& Reason);
	UFUNCTION() void HandlePurchase(const FString& Sku, EDabdabaPurchaseOutcome Outcome, const FString& Reason);
	UFUNCTION() void HandleAd(FName RewardId, EDabdabaAdOutcome Outcome, const FString& Detail);

	FString Tab;
};
