// Bank (and homes), Kaagaz (papers and e-challans), Food, and the counter of any shop in the city.

#pragma once

#include "Core/BharatTypes.h"
#include "CoreMinimal.h"
#include "UI/BharatScreen.h"
#include "UI/BharatVehicleScreens.h"
#include "BharatMoneyApps.generated.h"

struct FBharatRpcResult;

UCLASS()
class BHARAT_API UBharatBankApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Bank"); }

private:
	struct FHome
	{
		FString Id;
		FString Name;
		FString Zone;
		int64 Price = 0;
		int32 MinLevel = 0;
		int64 TaxDue = 0;
		bool bRoom = false;
		bool bTaken = false;
		bool bMine = false;
	};

	UWidget* BuildMoney(const FBharatUI& UI);
	UWidget* BuildHomes(const FBharatUI& UI);
	void Move(const TCHAR* RpcId);
	void LoadHomes();
	void HomeAction(const TCHAR* RpcId, const FHome& Home, const FText& Question);
	UFUNCTION() void HandleWallet(const FBharatWallet& Wallet);

	int64 Amount = 0;
	FString SendTo;
	FText SendToName;
	bool bHomes = false;
	bool bHomesLoaded = false;
	TArray<FHome> Homes;
};

/** One unpaid or paid fine, as challan_list returns it. */
struct BHARAT_API FBharatChallan
{
	FString Id;
	FString OffenceId;
	int64 Amount = 0;
	bool bPaid = false;
	bool bOverdue = false;
	bool bCourt = false;

	static void Parse(const FJsonObject& Payload, TArray<FBharatChallan>& Out);
	/** Ids that can be paid in one call (50 at most), with their total. */
	static TArray<FString> Payable(const TArray<FBharatChallan>& All, int64& OutTotal);
};

UCLASS()
class BHARAT_API UBharatKaagazApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Kaagaz"); }

private:
	struct FPaper
	{
		FText Kind;
		FText Detail;
		bool bValid = false;
	};

	void Load();
	TArray<FPaper> Papers;
	TArray<FBharatChallan> Challans;
	FString LicenceStatus;
	bool bLoaded = false;
	bool bFromCash = false;
};

UCLASS()
class BHARAT_API UBharatFoodApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Food"); }

private:
	struct FHeld
	{
		FName Id;
		int32 Quantity = 0;
	};

	void LoadBag();
	TArray<FHeld> Bag;
	bool bShowBag = false;
};

/** The counter of one shop. The argument is the shop id. */
UCLASS()
class BHARAT_API UBharatShopScreen : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Shop"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	void Buy(FName ItemId, const FString& VehicleId);
	bool bFromBank = false;
	TMap<FName, int32> Quantities;
	TArray<FBharatOwnedVehicle> Vehicles;
};
