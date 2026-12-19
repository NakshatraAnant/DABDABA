// Bank (and homes), Kaagaz (papers and e-challans), Food, and the counter of any shop in the city.

#pragma once

#include "Core/DabdabaTypes.h"
#include "CoreMinimal.h"
#include "UI/DabdabaScreen.h"
#include "UI/DabdabaVehicleScreens.h"
#include "DabdabaMoneyApps.generated.h"

struct FDabdabaRpcResult;

UCLASS()
class DABDABA_API UDabdabaBankApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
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

	struct FEntry
	{
		FText What;
		FText When;
		int64 Delta = 0;
		bool bBank = false;
	};

	UWidget* BuildMoney(const FDabdabaUI& UI);
	/** What a ledger reason such as "shop:shop_rto" means, in words. */
	FText ReasonText(const FString& Reason) const;
	void LoadStatement(bool bOlder);
	UWidget* BuildHomes(const FDabdabaUI& UI);
	void Move(const TCHAR* RpcId);
	void LoadHomes();
	void HomeAction(const TCHAR* RpcId, const FHome& Home, const FText& Question);
	UFUNCTION() void HandleWallet(const FDabdabaWallet& Wallet);

	int64 Amount = 0;
	FString SendTo;
	FText SendToName;
	bool bHomes = false;
	bool bHomesLoaded = false;
	TArray<FHome> Homes;
	TArray<FEntry> Entries;
	int64 OldestEntry = 0;
	bool bMoreEntries = false;
};

/** One unpaid or paid fine, as challan_list returns it. */
struct DABDABA_API FDabdabaChallan
{
	FString Id;
	FString OffenceId;
	int64 Amount = 0;
	bool bPaid = false;
	bool bOverdue = false;
	bool bCourt = false;

	static void Parse(const FJsonObject& Payload, TArray<FDabdabaChallan>& Out);
	/** Ids that can be paid in one call (50 at most), with their total. */
	static TArray<FString> Payable(const TArray<FDabdabaChallan>& All, int64& OutTotal);
};

UCLASS()
class DABDABA_API UDabdabaKaagazApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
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
	TArray<FDabdabaChallan> Challans;
	FString LicenceStatus;
	bool bLoaded = false;
	bool bFromCash = false;
};

UCLASS()
class DABDABA_API UDabdabaFoodApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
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
class DABDABA_API UDabdabaShopScreen : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Shop"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	void Buy(FName ItemId, const FString& VehicleId);
	bool bFromBank = false;
	TMap<FName, int32> Quantities;
	TArray<FDabdabaOwnedVehicle> Vehicles;
};
