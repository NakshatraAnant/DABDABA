// Health (body, treatment, needs) and Wardrobe (every outfit owned, period clothes included).

#pragma once

#include "Character/DabdabaCharacterTypes.h"
#include "CoreMinimal.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaHealthApps.generated.h"

UCLASS()
class DABDABA_API UDabdabaHealthApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual FName GetAppName() const override { return TEXT("Health"); }

private:
	UFUNCTION() void HandleChanged();
	int32 ShownNeeds = -1;
};

UCLASS()
class DABDABA_API UDabdabaWardrobeApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	/** Worn names as the appearance table writes them: "top", "outerwear". */
	static bool SlotFromId(const FString& SlotId, EDabdabaClothingSlot& OutSlot);
	static const TCHAR* SlotId(EDabdabaClothingSlot InSlot);
	/** Clothes given by history missions. */
	static bool IsPeriodItem(const FString& ItemId) { return ItemId.StartsWith(TEXT("cos_period_")); }

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Wardrobe"); }

private:
	UFUNCTION() void HandleChanged();
	EDabdabaClothingSlot Worn = EDabdabaClothingSlot::Top;
	bool bPeriodOnly = false;
};
