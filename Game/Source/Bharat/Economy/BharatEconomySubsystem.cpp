// Copyright [Working title]. All rights reserved.

#include "Economy/BharatEconomySubsystem.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Combat/BharatCombatComponent.h"
#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CoreMisc.h"
#include "Net/BharatPlayerState.h"

namespace
{
	const TCHAR* PayFromString(EBharatCurrency PayFrom)
	{
		return PayFrom == EBharatCurrency::Bank ? TEXT("bank") : TEXT("cash");
	}

	const FBharatPlayerProfile* LocalProfile(const UGameInstance* GameInstance)
	{
		const APlayerController* Controller = GameInstance ? GameInstance->GetFirstLocalPlayerController() : nullptr;
		const ABharatPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ABharatPlayerState>() : nullptr;
		return PlayerState ? &PlayerState->GetProfile() : nullptr;
	}
}

bool UBharatEconomySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Client service: the dedicated server never spends a player's money on their behalf.
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UBharatEconomySubsystem::Deinitialize()
{
	PendingPurchases.Reset();
	Super::Deinitialize();
}

FString UBharatEconomySubsystem::GetActiveCharacterId() const
{
	if (!CharacterIdOverride.IsEmpty())
	{
		return CharacterIdOverride;
	}
	const APlayerController* Controller = GetGameInstance() ? GetGameInstance()->GetFirstLocalPlayerController() : nullptr;
	const ABharatPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ABharatPlayerState>() : nullptr;
	return PlayerState ? PlayerState->GetCharacterId() : FString();
}

bool UBharatEconomySubsystem::ParseWallet(const FJsonObject& Object, FBharatWallet& OutWallet)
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

bool UBharatEconomySubsystem::ApplyWalletFromResponse(const TSharedPtr<FJsonObject>& Payload)
{
	if (!Payload.IsValid())
	{
		return false;
	}
	FBharatWallet Parsed;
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

void UBharatEconomySubsystem::SetWallet(const FBharatWallet& NewWallet)
{
	const bool bChanged = !bHasWallet || NewWallet.Cash != Wallet.Cash || NewWallet.Bank != Wallet.Bank || NewWallet.Gold != Wallet.Gold;
	Wallet = NewWallet;
	bHasWallet = true;
	if (bChanged)
	{
		OnWalletChanged.Broadcast(Wallet);
	}
}

void UBharatEconomySubsystem::RefreshWallet()
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	const FString CharacterId = GetActiveCharacterId();
	if (!Backend || CharacterId.IsEmpty())
	{
		UE_LOG(LogBharatEconomy, Verbose, TEXT("RefreshWallet skipped: %s"), Backend ? TEXT("no character yet") : TEXT("no backend"));
		return;
	}
	TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	TWeakObjectPtr<UBharatEconomySubsystem> WeakThis(this);
	Backend->CallRpc(TEXT("wallet_get"), Payload, FBharatRpcComplete::CreateLambda([WeakThis](const FBharatRpcResult& Result)
	{
		if (UBharatEconomySubsystem* Self = WeakThis.Get())
		{
			if (!Result.bOk || !Self->ApplyWalletFromResponse(Result.Payload))
			{
				UE_LOG(LogBharatEconomy, Warning, TEXT("wallet_get failed: %s"), *Result.Reason);
			}
		}
	}));
}

EBharatPurchaseBlock UBharatEconomySubsystem::CheckPurchase(FName ShopId, FName ItemId, int32 Quantity, EBharatCurrency PayFrom, int64& OutTotal) const
{
	OutTotal = 0;
	if (PayFrom == EBharatCurrency::Gold)
	{
		return EBharatPurchaseBlock::GoldNotAccepted;
	}
	if (Quantity <= 0 || Quantity > 1000)
	{
		return EBharatPurchaseBlock::BadQuantity;
	}
	const UBharatContentSubsystem* Content = GetGameInstance()->GetSubsystem<UBharatContentSubsystem>();
	const FBharatShopRow* Shop = Content ? Content->FindRow<FBharatShopRow>(BharatEconomyTables::Shops, ShopId) : nullptr;
	if (!Shop)
	{
		return EBharatPurchaseBlock::UnknownShop;
	}
	if (!Shop->Items.Contains(ItemId.ToString()))
	{
		return EBharatPurchaseBlock::ItemNotSold;
	}
	double Unit = 0.0;
	if (!BharatEconomy::GetUnitPrice(Content, *Shop, ItemId, Unit))
	{
		return EBharatPurchaseBlock::UnknownItem;
	}
	const UDataTable* Prices = Content->GetTable(BharatEconomyTables::Prices);
	const FBharatPriceRow* PriceRow = Prices ? Prices->FindRow<FBharatPriceRow>(ItemId, TEXT("CheckPurchase"), false) : nullptr;
	const bool bNeedsLicence = Shop->Requires == TEXT("weapon_licence") || (PriceRow && PriceRow->Requires == TEXT("weapon_licence"));
	const FBharatPlayerProfile* Profile = LocalProfile(GetGameInstance());
	if (bNeedsLicence && (!Profile || !Profile->bHasWeaponLicence))
	{
		return EBharatPurchaseBlock::NeedsWeaponLicence;
	}
	OutTotal = BharatEconomy::ExpectedTotal(Unit, Quantity, Shop->PriceModifierPercent);
	if (GetActiveCharacterId().IsEmpty())
	{
		return EBharatPurchaseBlock::NoCharacter;
	}
	const int64 Balance = PayFrom == EBharatCurrency::Bank ? Wallet.Bank : Wallet.Cash;
	if (bHasWallet && Balance < OutTotal)
	{
		return EBharatPurchaseBlock::NotEnoughMoney;
	}
	return EBharatPurchaseBlock::None;
}

void UBharatEconomySubsystem::BuyItem(FName ShopId, FName ItemId, int32 Quantity, EBharatCurrency PayFrom, FBharatRpcComplete OnComplete)
{
	auto Fail = [&OnComplete](const FString& Reason)
	{
		FBharatRpcResult Result;
		Result.bOk = false;
		Result.HttpStatus = 0;
		Result.Reason = Reason;
		OnComplete.ExecuteIfBound(Result);
	};

	int64 ExpectedTotal = 0;
	const EBharatPurchaseBlock Block = CheckPurchase(ShopId, ItemId, Quantity, PayFrom, ExpectedTotal);
	if (Block != EBharatPurchaseBlock::None)
	{
		Fail(StaticEnum<EBharatPurchaseBlock>()->GetNameStringByValue(static_cast<int64>(Block)));
		return;
	}
	const FString PendingKey = FString::Printf(TEXT("%s/%s/%d"), *ShopId.ToString(), *ItemId.ToString(), Quantity);
	if (PendingPurchases.Contains(PendingKey))
	{
		Fail(TEXT("in_progress"));
		return;
	}
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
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
	Payload->SetStringField(TEXT("idempotency_key"), BharatNewIdempotencyKey());

	PendingPurchases.Add(PendingKey);
	TWeakObjectPtr<UBharatEconomySubsystem> WeakThis(this);
	Backend->CallRpc(TEXT("shop_buy"), Payload, FBharatRpcComplete::CreateLambda([WeakThis, PendingKey, OnComplete](const FBharatRpcResult& Result)
	{
		if (UBharatEconomySubsystem* Self = WeakThis.Get())
		{
			Self->PendingPurchases.Remove(PendingKey);
			if (Result.bOk)
			{
				Self->ApplyWalletFromResponse(Result.Payload);
				// A bought weapon, ammo or vest should be usable now. The server reads the backend inventory itself.
				const APlayerController* Player = Self->GetGameInstance()->GetFirstLocalPlayerController();
				if (UBharatCombatComponent* Combat = Player ? UBharatCombatComponent::Get(Player->GetPawn()) : nullptr)
				{
					Combat->ServerRefreshInventory();
				}
			}
			else
			{
				UE_LOG(LogBharatEconomy, Log, TEXT("shop_buy %s refused: %s"), *PendingKey, *Result.Reason);
				// A price change since the tables were built shows up as a mismatch; refresh so the screen is right.
				Self->RefreshWallet();
			}
		}
		OnComplete.ExecuteIfBound(Result);
	}));
}

void UBharatEconomySubsystem::BuyItemBP(FName ShopId, FName ItemId, int32 Quantity, EBharatCurrency PayFrom, FBharatPurchaseResult OnResult)
{
	BuyItem(ShopId, ItemId, Quantity, PayFrom, FBharatRpcComplete::CreateLambda([OnResult](const FBharatRpcResult& Result)
	{
		OnResult.ExecuteIfBound(Result.bOk, Result.Reason);
	}));
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatEconomyWalletCommand(
	TEXT("Bharat.Economy.Wallet"),
	TEXT("Refreshes and prints the local player's wallet."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		if (UBharatEconomySubsystem* Economy = GameInstance ? GameInstance->GetSubsystem<UBharatEconomySubsystem>() : nullptr)
		{
			const FBharatWallet& Wallet = Economy->GetWallet();
			UE_LOG(LogBharatEconomy, Display, TEXT("Wallet (cached): cash %lld, bank %lld, gold %lld. Refreshing..."), Wallet.Cash, Wallet.Bank, Wallet.Gold);
			Economy->RefreshWallet();
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs GBharatEconomyBuyCommand(
	TEXT("Bharat.Economy.Buy"),
	TEXT("Bharat.Economy.Buy <shop_id> <item_id> [quantity] [cash|bank]: buys through shop_buy."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		UBharatEconomySubsystem* Economy = GameInstance ? GameInstance->GetSubsystem<UBharatEconomySubsystem>() : nullptr;
		if (!Economy || Args.Num() < 2)
		{
			UE_LOG(LogBharatEconomy, Display, TEXT("Usage: Bharat.Economy.Buy <shop_id> <item_id> [quantity] [cash|bank]"));
			return;
		}
		const int32 Quantity = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1;
		const EBharatCurrency PayFrom = Args.Num() > 3 && Args[3] == TEXT("bank") ? EBharatCurrency::Bank : EBharatCurrency::Cash;
		Economy->BuyItem(FName(*Args[0]), FName(*Args[1]), Quantity, PayFrom, FBharatRpcComplete::CreateLambda([](const FBharatRpcResult& Result)
		{
			UE_LOG(LogBharatEconomy, Display, TEXT("shop_buy: %s %s"), Result.bOk ? TEXT("ok") : TEXT("failed"), *Result.Reason);
		}));
	}));
#endif
