// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Economy/DabdabaInteractable.h"
#include "GameFramework/Actor.h"

#include "DabdabaVendorCart.generated.h"

class ADabdabaCharacter;
class UStaticMeshComponent;

/** One line of a cart's price board. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaCartItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Jobs") FName ItemId;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") int32 UnitPrice = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Jobs") int32 Stock = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaCartOpened, class ADabdabaVendorCart*, Cart, APawn*, Customer);

/** A vendor's cart. Everyone sees the board; customers use the context button to buy. */
UCLASS(Blueprintable)
class DABDABA_API ADabdabaVendorCart : public AActor, public IDabdabaInteractable
{
	GENERATED_BODY()

public:
	ADabdabaVendorCart();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Jobs") ADabdabaCharacter* GetVendor() const { return Vendor; }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Jobs") const TArray<FDabdabaCartItem>& GetBoard() const { return Board; }

	/** Server. */
	void SetVendor(ADabdabaCharacter* InVendor) { Vendor = InVendor; }
	void SetBoard(const TArray<FDabdabaCartItem>& InBoard) { Board = InBoard; }

	virtual FText GetInteractionLabel(APawn* User) const override;
	virtual bool CanInteract(APawn* User) const override;
	virtual void Interact(APawn* User) override;

	/** Fires on the customer's client; the UI opens the board and buys with UDabdabaJobComponent::ServerBuyFromCart. */
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Jobs") FDabdabaCartOpened OnCartOpened;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Dabdaba|Jobs") TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(Replicated) TObjectPtr<ADabdabaCharacter> Vendor;
	UPROPERTY(Replicated) TArray<FDabdabaCartItem> Board;
};
