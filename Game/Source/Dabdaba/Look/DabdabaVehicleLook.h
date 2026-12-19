// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Rules/LookRules.h"

#include "DabdabaVehicleLook.generated.h"

class UPrimitiveComponent;
class UStaticMeshComponent;
struct FDabdabaLookVehicleDressRow;

/**
 * Dust, mud, dents, faded paint, stickers and garlands. Each vehicle gets its own wear from its seed, so every phone
 * sees the same auto. The paint material reads the wear from custom primitive data, which keeps vehicles in one batch:
 * 0 dirt, 1 mud, 2 dents, 3 fade, 4 sticker (0 none, otherwise its number in the sticker atlas, counted from 1).
 */
UCLASS(ClassGroup = (Dabdaba))
class DABDABA_API UDabdabaVehicleLookComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaVehicleLookComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** The dress row of a vehicle, or null. */
	static const FDabdabaLookVehicleDressRow* FindDress(const UObject* WorldContext, FName VehicleRow);

	/** Wear of any vehicle in the weather now. Damage is 0 for new and 1 for wrecked. */
	static dabdaba::rules::FVehicleWear WearFor(const UObject* WorldContext, FName VehicleRow, uint64 Seed, float Damage);
	static void ApplyWear(UPrimitiveComponent& Body, const UObject* WorldContext, FName VehicleRow, const dabdaba::rules::FVehicleWear& Wear);

	/** Number of a sticker in the atlas, counted from 1 through every row of the table; 0 when unknown. */
	static int32 StickerNumber(const UObject* WorldContext, const FString& Sticker);

private:
	void Refresh();
	void HangAccessories(uint32 Wanted);

	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Accessories;
	uint64 Seed = 0;
	uint32 Hung = 0;
};
