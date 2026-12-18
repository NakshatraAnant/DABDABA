// Sheets that open at a place in the world: fuel pump, garage and licence office, plus the papers a police check shows.

#pragma once

#include "CoreMinimal.h"
#include "UI/BharatScreen.h"
#include "Vehicles/BharatVehicleDocumentsComponent.h"
#include "BharatVehicleScreens.generated.h"

class ABharatVehiclePawn;
class ABharatVehiclePointBase;
class UBharatVehicleInteractionComponent;

/** A sheet that belongs to a place. It closes when the player walks away from it. */
UCLASS(Abstract)
class BHARAT_API UBharatPointScreen : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	void SetPoint(AActor* InPoint);
	static constexpr double ReachCm = 800.0;

protected:
	virtual void Poll() override;
	virtual bool GoesBackToPhone() const override { return false; }
	UBharatVehicleInteractionComponent* GetInteraction() const;
	/** The vehicle the player sits in, or the closest one standing at this place. */
	ABharatVehiclePawn* FindVehicle() const;

	TWeakObjectPtr<AActor> Point;
	bool bFromBank = false;

private:
	TWeakObjectPtr<ABharatVehiclePawn> ShownVehicle;
};

UCLASS()
class BHARAT_API UBharatFuelScreen : public UBharatPointScreen
{
	GENERATED_BODY()

public:
	/** Whole units that still fit, the way the pump sells them. */
	static int32 UnitsThatFit(double InTank, double TankUnits);

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Fuel"); }

private:
	int32 Units = 0;
};

/** One vehicle of the player's, as inventory_list returns it. */
struct BHARAT_API FBharatOwnedVehicle
{
	FString Id;
	FString Row;
	FString Plate;

	static void Parse(const FJsonObject& Payload, TArray<FBharatOwnedVehicle>& OutVehicles, int32& OutSlots);
};

UCLASS()
class BHARAT_API UBharatGarageScreen : public UBharatPointScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Garage"); }

private:
	TArray<FBharatOwnedVehicle> Vehicles;
	int32 Slots = 0;
	bool bLoaded = false;
};

/** The licence office counter: the written test for each class, the fees, and collecting an issued licence. */
UCLASS()
class BHARAT_API UBharatRtoScreen : public UBharatPointScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Rto"); }
};

/** Papers shown at a police check, to both the officer and the driver. */
UCLASS()
class BHARAT_API UBharatPapersScreen : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	void ShowPapers(const FBharatVehicleDocuments& InPapers, const FText& InDriver);

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Papers"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	FBharatVehicleDocuments Papers;
	FText Driver;
};
