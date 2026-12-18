// Health (body, treatment, needs) and Wardrobe (every outfit owned, period clothes included).

#pragma once

#include "Character/BharatCharacterTypes.h"
#include "CoreMinimal.h"
#include "UI/BharatScreen.h"
#include "BharatHealthApps.generated.h"

UCLASS()
class BHARAT_API UBharatHealthApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual void Poll() override;
	virtual FName GetAppName() const override { return TEXT("Health"); }

private:
	UFUNCTION() void HandleChanged();
	int32 ShownNeeds = -1;
};

UCLASS()
class BHARAT_API UBharatWardrobeApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	/** Worn names as the appearance table writes them: "top", "outerwear". */
	static bool SlotFromId(const FString& SlotId, EBharatClothingSlot& OutSlot);
	static const TCHAR* SlotId(EBharatClothingSlot InSlot);
	/** Clothes given by history missions. */
	static bool IsPeriodItem(const FString& ItemId) { return ItemId.StartsWith(TEXT("cos_period_")); }

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Wardrobe"); }

private:
	UFUNCTION() void HandleChanged();
	EBharatClothingSlot Worn = EBharatClothingSlot::Top;
	bool bPeriodOnly = false;
};
