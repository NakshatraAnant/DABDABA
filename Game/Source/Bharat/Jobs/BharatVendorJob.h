// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Jobs/BharatJobBase.h"

#include "BharatVendorJob.generated.h"

class ABharatVendorCart;

/**
 * Street-food vendor: put the cart down, set prices, serve the queue. Stock is the player's own inventory, which Nakama
 * reduces with every sale. Reports item, quantity and the board price, all checked again by Nakama.
 */
UCLASS()
class BHARAT_API UBharatVendorJob : public UBharatJobBase
{
	GENERATED_BODY()

public:
	virtual void BeginShift() override;
	virtual void EndShift() override;
	virtual void TickJob(float DeltaSeconds) override;
	virtual void HandleAction(const FBharatJobActionRequest& Request) override;

	bool SellToPlayer(ABharatCharacter* Buyer, FName ItemId, int32 Quantity, int32 UnitPriceSeen);

	/** Customers per minute for an average price percent: cheap carts draw a crowd, dear ones empty the street. */
	static double CustomersPerMinute(double BasePerMinute, double AveragePricePercent);

private:
	void PlaceCart();
	void LoadStock();
	void PublishBoard();
	double StreetPrice(FName ItemId) const;
	bool IsAtCart() const;
	int32 SalesInLastMinute();
	/** Takes the units off the board and reports the sale; a refusal reloads the true stock. */
	void Sell(FName ItemId, int32 Quantity, ABharatCharacter* Buyer);
	virtual void OnReported(const FBharatJobPayment& Payment) override;

	UPROPERTY() TObjectPtr<ABharatVendorCart> Cart;
	TMap<FName, int32> Stock;
	TMap<FName, double> PricePercent;
	/** Times of units sold, one entry per unit, for the sales-rate rule. */
	TArray<double> SoldAt;
	double CustomerProgress = 0.0;
};
