// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Economy/BharatInteractable.h"
#include "GameFramework/Actor.h"

#include "BharatVendorCart.generated.h"

class ABharatCharacter;
class UStaticMeshComponent;

/** One line of a cart's price board. */
USTRUCT(BlueprintType)
struct BHARAT_API FBharatCartItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Jobs") FName ItemId;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") int32 UnitPrice = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") int32 Stock = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatCartOpened, class ABharatVendorCart*, Cart, APawn*, Customer);

/** A vendor's cart. Everyone sees the board; customers use the context button to buy. */
UCLASS(Blueprintable)
class BHARAT_API ABharatVendorCart : public AActor, public IBharatInteractable
{
	GENERATED_BODY()

public:
	ABharatVendorCart();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "Bharat|Jobs") ABharatCharacter* GetVendor() const { return Vendor; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Jobs") const TArray<FBharatCartItem>& GetBoard() const { return Board; }

	/** Server. */
	void SetVendor(ABharatCharacter* InVendor) { Vendor = InVendor; }
	void SetBoard(const TArray<FBharatCartItem>& InBoard) { Board = InBoard; }

	virtual FText GetInteractionLabel(APawn* User) const override;
	virtual bool CanInteract(APawn* User) const override;
	virtual void Interact(APawn* User) override;

	/** Fires on the customer's client; the UI opens the board and buys with UBharatJobComponent::ServerBuyFromCart. */
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Jobs") FBharatCartOpened OnCartOpened;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Bharat|Jobs") TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(Replicated) TObjectPtr<ABharatCharacter> Vendor;
	UPROPERTY(Replicated) TArray<FBharatCartItem> Board;
};
