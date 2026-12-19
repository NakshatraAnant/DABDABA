// Copyright DABDABA. All rights reserved.

#include "Economy/DabdabaEconomySubsystem.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Combat/DabdabaCombatComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CoreMisc.h"
#include "Net/DabdabaPlayerState.h"

namespace
{
	const TCHAR* PayFromString(EDabdabaCurrency PayFrom)
	{
		return PayFrom == EDabdabaCurrency::Bank ? TEXT("bank") : TEXT("cash");
	}

	const FDabdabaPlayerProfile* LocalProfile(const UGameInstance* GameInstance)
	{
		const APlayerController* Controller = GameInstance ? GameInstance->GetFirstLocalPlayerController() : nullptr;
		const ADabdabaPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ADabdabaPlayerState>() : nullptr;
		return PlayerState ? &PlayerState->GetProfile() : nullptr;
	}
}

bool UDabdabaEconomySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Client service: the dedicated server never spends a player's money on their behalf.
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UDabdabaEconomySubsystem::Deinitialize()
{
	PendingPurchases.Reset();
	Super::Deinitialize();
}

FString UDabdabaEconomySubsystem::GetActiveCharacterId() const
{
	if (!CharacterIdOverride.IsEmpty())
	{
		return CharacterIdOverride;
	}
	const APlayerController* Controller = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	const ADabdabaPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	return PlayerState ? PlayerState->GetCharacterId() : FString();
}

bool UDabdabaEconomySubsystem::ParseWallet(const FJsonObject& Object, FDabdabaWallet& OutWallet)
{
	double Cash = 0.0;
	double Bank = 0.0;
	double Gold = 0.0;
	if (!Object.TryGetNumberField(TEXT("cash"), Cash) || !Object.TryGetNumberField(TEXT("bank"), Bank))
	{
		return false;
	}
	Object.TryGetNumberField(TEXT("gold"), Gold);
	OutWallet.Cash = static_cast<int64>(Cash);
	OutWallet.Bank = static_cast<int64>(Bank);
	OutWallet.Gold = static_cast<int64>(Gold);
	return true;
}

bool UDabdabaEconomySubsystem::ApplyWalletFromResponse(const TSharedPtr<FJsonObject>& Payload)
{
	if (!Payload.IsValid())
	{
		return false;
	}
	FDabdabaWallet Parsed;
	const TSharedPtr<FJsonObject>* Nested = nullptr;
	if (Payload->TryGetObjectField(TEXT("wallet"), Nested) && Nested && Nested->IsValid() && ParseWallet(**Nested, Parsed))
	{
		SetWallet(Parsed);
		return true;
	}
	if (ParseWallet(*Payload, Parsed))
	{
		SetWallet(Parsed);
		return true;
	}
	return false;
}

void UDabdabaEconomySubsystem::SetWallet(const FDabdabaWallet& NewWallet)
{
	const bool bChanged = !bHasWallet || NewWallet.Cash != Wallet.Cash || NewWallet.Bank != Wallet.Bank || NewWallet.Gold != Wallet.Gold;
	Wallet = NewWallet;
	bHasWallet = true;
	if (bChanged)
	{
		OnWalletChanged.Broadcast(Wallet);
	}
}

void UDabdabaEconomySubsystem::RefreshWallet()
{
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	const FString CharacterId = GetActiveCharacterId();
	if (!Backend || CharacterId.IsEmpty())
	{
		UE_LOG(LogDabdabaEconomy, Verbose, TEXT("RefreshWallet skipped: %s"), Backend ? TEXT("no character yet") : TEXT("no backend"));
		return;
	}
	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	TWeakObjectPtr<UDabdabaEconomySubsystem> WeakThis(this);
	Backend->CallRpc(TEXT("wallet_get"), Payload, FDabdabaRpcComplete::CreateLambda([WeakThis](const FDabdabaRpcResult& Result)
	{
		if (UDabdabaEconomySubsystem* Self = WeakThis.Get())
		{
			if (!Result.bOk || !Self->ApplyWalletFromResponse(Result.Payload))
			{
				UE_LOG(LogDabdabaEconomy, Warning, TEXT("wallet_get failed: %s"), *Result.Reason);
			}
		}
	}));
}

EDabdabaPurchaseBlock UDabdabaEconomySubsystem::CheckPurchase(FName ShopId, FName ItemId, int32 Quantity, EDabdabaCurrency PayFrom, int64& OutTotal) const
{
	OutTotal = 0;
	if (PayFrom == EDabdabaCurrency::Gold)
	{
		return EDabdabaPurchaseBlock::GoldNotAccepted;
	}
	if (Quantity <= 0 || Quantity > 1000)
	{
		return EDabdabaPurchaseBlock::BadQuantity;
	}
	const UDabdabaContentSubsystem* Content = GetGameInstance()->GetSubsystem<UDabdabaContentSubsystem>();
	const FDabdabaShopRow* Shop = Content ? Content->FindRow<FDabdabaShopRow>(DabdabaEconomyTables::Shops, ShopId) : nullptr;
	if (!Shop)
	{
		return EDabdabaPurchaseBlock::UnknownShop;
	}
	if (!Shop->Items.Contains(ItemId.ToString()))
	{
		return EDabdabaPurchaseBlock::ItemNotSold;
	}
	double Unit = 0.0;
	if (!DabdabaEconomy::GetUnitPrice(Content, *Shop, ItemId, Unit))
	{
		return EDabdabaPurchaseBlock::UnknownItem;
	}
	const UDataTable* Prices = Content->GetTable(DabdabaEconomyTables::Prices);
	const FDabdabaPriceRow* PriceRow = Prices ? Prices->FindRow<FDabdabaPriceRow>(ItemId, TEXT("CheckPurchase"), false) : nullptr;
	const bool bNeedsLicence = Shop->Requires == TEXT("weapon_licence") || (PriceRow && PriceRow->Requires == TEXT("weapon_licence"));
	const FDabdabaPlayerProfile* Profile = LocalProfile(GetGameInstance());
	if (bNeedsLicence && (!Profile || !Profile->bHasWeaponLicence))
	{
		return EDabdabaPurchaseBlock::NeedsWeaponLicence;
	}
	OutTotal = DabdabaEconomy::ExpectedTotal(Unit, Quantity, Shop->PriceModifierPercent);
	if (GetActiveCharacterId().IsEmpty())
	{
		return EDabdabaPurchaseBlock::NoCharacter;
	}
	const int64 Balance = PayFrom == EDabdabaCurrency::Bank ? Wallet.Bank : Wallet.Cash;
	if (bHasWallet && Balance < OutTotal)
	{
		return EDabdabaPurchaseBlock::NotEnoughMoney;
	}
	return EDabdabaPurchaseBlock::None;
}

void UDabdabaEconomySubsystem::BuyItem(FName ShopId, FName ItemId, int32 Quantity, EDabdabaCurrency PayFrom, FDabdabaRpcComplete OnComplete)
{
	auto Fail = [&OnComplete](const FString& Reason)
	{
		FDabdabaRpcResult Result;
		Result.bOk = false;
		Result.HttpStatus = 0;
		Result.Reason = Reason;
		OnComplete.ExecuteIfBound(Result);
	};

	int64 ExpectedTotal = 0;
	const EDabdabaPurchaseBlock Block = CheckPurchase(ShopId, ItemId, Quantity, PayFrom, ExpectedTotal);
	if (Block != EDabdabaPurchaseBlock::None)
	{
		Fail(StaticEnum<EDabdabaPurchaseBlock>()->GetNameStringByValue(static_cast<int64>(Block)));
		return;
	}
	const FString PendingKey = FString::Printf(TEXT("%s/%s/%d"), *ShopId.ToString(), *ItemId.ToString(), Quantity);
	if (PendingPurchases.Contains(PendingKey))
	{
		Fail(TEXT("in_progress"));
		return;
	}
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	if (!Backend)
	{
		Fail(TEXT("no_backend"));
		return;
	}

	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), GetActiveCharacterId());
	Payload->SetStringField(TEXT("shop_id"), ShopId.ToString());
	Payload->SetStringField(TEXT("item_id"), ItemId.ToString());
	Payload->SetNumberField(TEXT("quantity"), Quantity);
	Payload->SetStringField(TEXT("pay_from"), PayFromString(PayFrom));
	Payload->SetNumberField(TEXT("expected_total"), static_cast<double>(ExpectedTotal));
	// One key per purchase attempt: the backend client retries with the same key, so a lost reply never charges twice.
	Payload->SetStringField(TEXT("idempotency_key"), DabdabaNewIdempotencyKey());

	PendingPurchases.Add(PendingKey);
	TWeakObjectPtr<UDabdabaEconomySubsystem> WeakThis(this);
	Backend->CallRpc(TEXT("shop_buy"), Payload, FDabdabaRpcComplete::CreateLambda([WeakThis, PendingKey, OnComplete](const FDabdabaRpcResult& Result)
	{
		if (UDabdabaEconomySubsystem* Self = WeakThis.Get())
		{
			Self->PendingPurchases.Remove(PendingKey);
			if (Result.bOk)
			{
				Self->ApplyWalletFromResponse(Result.Payload);
				// A bought weapon, ammo or vest should be usable now. The server reads the backend inventory itself.
				const APlayerController* Player = Self->GetGameInstance()->GetFirstLocalPlayerController();
				if (UDabdabaCombatComponent* Combat = Player ? UDabdabaCombatComponent::Get(Player->GetPawn()) : nullptr)
				{
					Combat->ServerRefreshInventory();
				}
			}
			else
			{
				UE_LOG(LogDabdabaEconomy, Log, TEXT("shop_buy %s refused: %s"), *PendingKey, *Result.Reason);
				// A price change since the tables were built shows up as a mismatch; refresh so the screen is right.
				Self->RefreshWallet();
			}
		}
		OnComplete.ExecuteIfBound(Result);
	}));
}

void UDabdabaEconomySubsystem::BuyItemBP(FName ShopId, FName ItemId, int32 Quantity, EDabdabaCurrency PayFrom, FDabdabaPurchaseResult OnResult)
{
	BuyItem(ShopId, ItemId, Quantity, PayFrom, FDabdabaRpcComplete::CreateLambda([OnResult](const FDabdabaRpcResult& Result)
	{
		OnResult.ExecuteIfBound(Result.bOk, Result.Reason);
	}));
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaEconomyWalletCommand(
	TEXT("Dabdaba.Economy.Wallet"),
	TEXT("Refreshes and prints the local player's wallet."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		if (UDabdabaEconomySubsystem* Economy = GameInstance ? GameInstance->GetSubsystem<UDabdabaEconomySubsystem>() : nullptr)
		{
			const FDabdabaWallet& Wallet = Economy->GetWallet();
			UE_LOG(LogDabdabaEconomy, Display, TEXT("Wallet (cached): cash %lld, bank %lld, gold %lld. Refreshing..."), Wallet.Cash, Wallet.Bank, Wallet.Gold);
			Economy->RefreshWallet();
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GDabdabaEconomyBuyCommand(
	TEXT("Dabdaba.Economy.Buy"),
	TEXT("Dabdaba.Economy.Buy <shop_id> <item_id> [quantity] [cash|bank]: buys through shop_buy."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		UDabdabaEconomySubsystem* Economy = GameInstance ? GameInstance->GetSubsystem<UDabdabaEconomySubsystem>() : nullptr;
		if (!Economy || Args.Num() < 2)
		{
			UE_LOG(LogDabdabaEconomy, Display, TEXT("Usage: Dabdaba.Economy.Buy <shop_id> <item_id> [quantity] [cash|bank]"));
			return;
		}
		const int32 Quantity = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1;
		const EDabdabaCurrency PayFrom = Args.Num() > 3 && Args[3] == TEXT("bank") ? EDabdabaCurrency::Bank : EDabdabaCurrency::Cash;
		Economy->BuyItem(FName(*Args[0]), FName(*Args[1]), Quantity, PayFrom, FDabdabaRpcComplete::CreateLambda([](const FDabdabaRpcResult& Result)
		{
			UE_LOG(LogDabdabaEconomy, Display, TEXT("shop_buy: %s %s"), Result.bOk ? TEXT("ok") : TEXT("failed"), *Result.Reason);
		}));
	}));
#endif
