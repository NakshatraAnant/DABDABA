// Sheets that open at a place in the world: fuel pump, garage and licence office, plus the papers a police check shows.

#pragma once

#include "CoreMinimal.h"
#include "UI/DabdabaScreen.h"
#include "Vehicles/DabdabaVehicleDocumentsComponent.h"
#include "DabdabaVehicleScreens.generated.h"

class ADabdabaVehiclePawn;
class ADabdabaVehiclePointBase;
class UDabdabaVehicleInteractionComponent;

/** A sheet that belongs to a place. It closes when the player walks away from it. */
UCLASS(Abstract)
class DABDABA_API UDabdabaPointScreen : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	void SetPoint(AActor* InPoint);
	static constexpr double ReachCm = 800.0;

protected:
	virtual void Poll() override;
	virtual bool GoesBackToPhone() const override { return false; }
	UDabdabaVehicleInteractionComponent* GetInteraction() const;
	/** The vehicle the player sits in, or the closest one standing at this place. */
	ADabdabaVehiclePawn* FindVehicle() const;

	TWeakObjectPtr<AActor> Point;
	bool bFromBank = false;

private:
	TWeakObjectPtr<ADabdabaVehiclePawn> ShownVehicle;
};

UCLASS()
class DABDABA_API UDabdabaFuelScreen : public UDabdabaPointScreen
{
	GENERATED_BODY()

public:
	/** Whole units that still fit, the way the pump sells them. */
	static int32 UnitsThatFit(double InTank, double TankUnits);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Fuel"); }

private:
	int32 Units = 0;
};

/** One vehicle of the player's, as inventory_list returns it. */
struct DABDABA_API FDabdabaOwnedVehicle
{
	FString Id;
	FString Row;
	FString Plate;

	static void Parse(const FJsonObject& Payload, TArray<FDabdabaOwnedVehicle>& OutVehicles, int32& OutSlots);
};

UCLASS()
class DABDABA_API UDabdabaGarageScreen : public UDabdabaPointScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Garage"); }

private:
	TArray<FDabdabaOwnedVehicle> Vehicles;
	int32 Slots = 0;
	bool bLoaded = false;
};

/** The licence office counter: the written test for each class, the fees, and collecting an issued licence. */
UCLASS()
class DABDABA_API UDabdabaRtoScreen : public UDabdabaPointScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Rto"); }
};

/** Papers shown at a police check, to both the officer and the driver. */
UCLASS()
class DABDABA_API UDabdabaPapersScreen : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	void ShowPapers(const FDabdabaVehicleDocuments& InPapers, const FText& InDriver);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Papers"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	FDabdabaVehicleDocuments Papers;
	FText Driver;
};
