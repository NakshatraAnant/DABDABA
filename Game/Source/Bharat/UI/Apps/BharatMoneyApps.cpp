// See BharatMoneyApps.h.

#include "UI/Apps/BharatMoneyApps.h"

#include "Backend/BharatBackendJson.h"
#include "Character/BharatCharacter.h"
#include "Character/BharatNeedsComponent.h"
#include "Core/BharatContentSubsystem.h"
#include "Core/BharatSettings.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Economy/BharatEconomyTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "UI/BharatClientSettings.h"
#include "UI/BharatUIManager.h"
#include "Vehicles/BharatVehicleTypes.h"

namespace
{
	constexpr double SendReachCm = 1000.0;
	constexpr int32 MaxChallansPerCall = 50;
	const FName FoodShopType(TEXT("food"));

	TArray<const FJsonObject*> ObjectsIn(const FJsonObject& Payload, const TCHAR* Field)
	{
		TArray<const FJsonObject*> Out;
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Payload.TryGetArrayField(Field, List))
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject>* Item = nullptr;
				if (Value.IsValid() && Value->TryGetObject(Item) && Item && Item->IsValid())
				{
					Out.Add(Item->Get());
				}
			}
		}
		return Out;
	}

	const FBharatPriceRow* PriceOf(const UBharatContentSubsystem* Content, FName ItemId)
	{
		const UDataTable* Table = Content ? Content->GetTable(BharatEconomyTables::Prices) : nullptr;
		return Table ? Table->FindRow<FBharatPriceRow>(ItemId, TEXT("Shop"), false) : nullptr;
	}

	FText ItemName(const UObject* Context, const UBharatContentSubsystem* Content, FName ItemId)
	{
		if (const FBharatPriceRow* Price = PriceOf(Content, ItemId))
		{
			return FText::FromString(Price->DisplayName);
		}
		const FBharatVehicleRow* Vehicle = FBharatVehicleStatics::FindVehicle(Context, ItemId);
		return Vehicle ? Vehicle->DisplayName : FText::FromName(ItemId);
	}

	/** "Filling and refreshing" in numbers: what a snack does, before paying for it. */
	FText EffectsText(const FBharatPriceRow& Row)
	{
		TArray<FString> Parts;
		auto Add = [&Parts](const TCHAR* Key, float Value)
		{
			if (!FMath::IsNearlyZero(Value))
			{
				Parts.Add(FString::Printf(TEXT("%s %+d"), *BharatText::Get(Key).ToString(), FMath::RoundToInt(Value)));
			}
		};
		Add(TEXT("Need.hunger"), Row.EffectsHunger);
		Add(TEXT("Need.thirst"), Row.EffectsThirst);
		Add(TEXT("Need.energy"), Row.EffectsEnergy);
		Add(TEXT("Need.hygiene"), Row.EffectsHygiene);
		return FText::FromString(FString::Join(Parts, TEXT("  ")));
	}
}

void UBharatBankApp::OnShown()
{
	if (UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>())
	{
		Economy->OnWalletChanged.AddUniqueDynamic(this, &UBharatBankApp::HandleWallet);
		Economy->RefreshWallet();
	}
}

void UBharatBankApp::HandleWallet(const FBharatWallet&)
{
	Redraw();
}

void UBharatBankApp::Move(const TCHAR* RpcId)
{
	if (Amount <= 0)
	{
		SetStatus(BharatText::Reason(TEXT("bad_amount")), true);
		return;
	}
	const TSharedRef<FJsonObject> Payload = CharacterPayload();
	Payload->SetNumberField(TEXT("amount"), static_cast<double>(Amount));
	if (!SendTo.IsEmpty() && FCString::Strcmp(RpcId, TEXT("bank_transfer")) == 0)
	{
		Payload->SetStringField(TEXT("to_character_id"), SendTo);
	}
	AddKey(Payload);
	CallRpc(RpcId, Payload, [this](const FJsonObject& Reply)
	{
		const int64 Fee = BharatBackendJson::GetInt64(Reply, TEXT("fee"));
		SetStatus(Fee > 0 ? BharatText::Format(TEXT("Bank.DoneFee"), BharatText::Rupees(Fee)) : BharatText::Get(TEXT("Bank.Done")), false);
		Amount = 0;
		Redraw();
	});
}

UWidget* UBharatBankApp::BuildApp(const FBharatUI& UI)
{
	UWidget* Tabs = UI.Row({
		UI.Button(BharatText::Get(TEXT("Bank.Money")), [this]() { bHomes = false; Redraw(); }, bHomes ? EBharatButtonStyle::Outline : EBharatButtonStyle::Selected),
		UI.Button(BharatText::Get(TEXT("Bank.Homes")), [this]() { bHomes = true; if (!bHomesLoaded) { LoadHomes(); } Redraw(); }, bHomes ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline) });
	return UI.Column({ FBharatItem(Tabs, 0.f, HAlign_Left), FBharatItem(MainScroll(UI, bHomes ? BuildHomes(UI) : BuildMoney(UI)), 1.f) });
}

UWidget* UBharatBankApp::BuildMoney(const FBharatUI& UI)
{
	const UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>();
	const FBharatWallet Wallet = Economy ? Economy->GetWallet() : FBharatWallet();
	auto Tile = [&UI](const TCHAR* Key, const FText& Value)
	{
		return FBharatItem(UI.Box(UI.Column({ UI.Small(BharatText::Get(Key)), UI.Heading(Value, 26.f) }, 0.f)), 1.f);
	};
	const bool bIdle = Pending == 0;
	TArray<FBharatItem> Rows = {
		UI.Row({ Tile(TEXT("Bank.Balance"), BharatText::Rupees(Wallet.Bank)), Tile(TEXT("Bank.Cash"), BharatText::Rupees(Wallet.Cash)), Tile(TEXT("Bank.Gold"), BharatText::Gold(Wallet.Gold)) }),
		UI.Input(BharatText::Get(TEXT("Bank.Amount")), Amount > 0 ? FString::Printf(TEXT("%lld"), Amount) : FString(), [this](const FString& Text) { Amount = FMath::Max<int64>(0, FCString::Atoi64(*Text)); }, 9),
		UI.Row({ FBharatItem(UI.Button(BharatText::Get(TEXT("Bank.Deposit")), [this]() { Move(TEXT("bank_deposit")); }, EBharatButtonStyle::Primary, 44.f, bIdle), 1.f),
			FBharatItem(UI.Button(BharatText::Get(TEXT("Bank.Withdraw")), [this]() { Move(TEXT("bank_withdraw")); }, EBharatButtonStyle::Outline, 44.f, bIdle), 1.f) }),
		UI.Section(BharatText::Get(TEXT("Bank.Send"))), UI.Small(BharatText::Get(TEXT("Bank.SendHelp"))) };
	const ABharatCharacter* Me = GetBharatCharacter();
	TArray<UWidget*> People;
	if (Me && GetWorld())
	{
		for (TActorIterator<ABharatCharacter> It(GetWorld()); It; ++It)
		{
			const ABharatPlayerState* State = *It != Me ? It->GetPlayerState<ABharatPlayerState>() : nullptr;
			if (!State || State->GetCharacterId().IsEmpty() || FVector::Dist(It->GetActorLocation(), Me->GetActorLocation()) > SendReachCm)
			{
				continue;
			}
			const FString Id = State->GetCharacterId();
			const FText Name = State->GetPublicName();
			People.Add(UI.Button(Name, [this, Id, Name]() { SendTo = Id; SendToName = Name; Redraw(); }, SendTo == Id ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline));
		}
	}
	Rows.Add(People.Num() > 0 ? static_cast<UWidget*>(UI.Wrap(People)) : UI.Small(BharatText::Get(TEXT("Bank.Nobody"))));
	if (!SendTo.IsEmpty())
	{
		Rows.Add(UI.Button(BharatText::Format(TEXT("Bank.SendTo"), SendToName), [this]()
		{
			if (Amount <= 0)
			{
				SetStatus(BharatText::Reason(TEXT("bad_amount")), true);
				return;
			}
			Confirm(BharatText::Get(TEXT("Bank.Send")), BharatText::Format(TEXT("Bank.SendConfirm"), BharatText::Rupees(Amount), SendToName), BharatText::Get(TEXT("Bank.SendYes")), [this]() { Move(TEXT("bank_transfer")); });
		}, EBharatButtonStyle::Primary, 44.f, bIdle));
	}
	return UI.Column(Rows);
}

void UBharatBankApp::LoadHomes()
{
	const UBharatClientSettings* Settings = Sub<UBharatClientSettings>();
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("server_id"), Settings ? Settings->GetPrefs().LastServerId : FString());
	CallRpc(TEXT("property_list"), Payload, [this](const FJsonObject& Reply)
	{
		Homes.Reset();
		bHomesLoaded = true;
		const FString Me = GetCharacterId();
		for (const FJsonObject* Item : ObjectsIn(Reply, TEXT("flats")))
		{
			FHome& Home = Homes.AddDefaulted_GetRef();
			Home.Id = BharatBackendJson::GetString(*Item, TEXT("id"));
			Home.Name = BharatBackendJson::GetString(*Item, TEXT("name"));
			Home.Zone = BharatBackendJson::GetString(*Item, TEXT("zone"));
			Home.Price = BharatBackendJson::GetInt64(*Item, TEXT("price"));
			Home.MinLevel = static_cast<int32>(BharatBackendJson::GetInt64(*Item, TEXT("min_level")));
			Home.TaxDue = BharatBackendJson::GetInt64(*Item, TEXT("tax_due"));
			if (const TSharedPtr<FJsonObject> Owner = BharatBackendJson::GetObject(*Item, TEXT("owner")))
			{
				Home.bTaken = true;
				Home.bMine = BharatBackendJson::GetString(*Owner, TEXT("character_id")) == Me;
			}
		}
		for (const FJsonObject* Item : ObjectsIn(Reply, TEXT("rooms")))
		{
			FHome& Home = Homes.AddDefaulted_GetRef();
			Home.bRoom = true;
			Home.Id = BharatBackendJson::GetString(*Item, TEXT("id"));
			Home.Name = BharatBackendJson::GetString(*Item, TEXT("name"));
			Home.Zone = BharatBackendJson::GetString(*Item, TEXT("zone"));
			Home.Price = BharatBackendJson::GetInt64(*Item, TEXT("rent"));
			Home.MinLevel = static_cast<int32>(BharatBackendJson::GetInt64(*Item, TEXT("min_level")));
			Home.bTaken = BharatBackendJson::GetBool(*Item, TEXT("taken"));
			Home.bMine = BharatBackendJson::GetBool(*Item, TEXT("mine"));
		}
		Redraw();
	});
}

void UBharatBankApp::HomeAction(const TCHAR* RpcId, const FHome& Home, const FText& Question)
{
	const FString Id = Home.Id;
	const bool bRoom = Home.bRoom;
	const FString Rpc = RpcId;
	Confirm(FText::FromString(Home.Name), Question, BharatText::Get(TEXT("Pay.Pay")), [this, Id, bRoom, Rpc]()
	{
		const TSharedRef<FJsonObject> Payload = CharacterPayload();
		Payload->SetStringField(bRoom ? TEXT("room_id") : TEXT("flat_id"), Id);
		AddKey(Payload);
		CallRpc(Rpc, Payload, [this](const FJsonObject&)
		{
			SetStatus(BharatText::Get(TEXT("Bank.Done")), false);
			LoadHomes();
		});
	});
}

UWidget* UBharatBankApp::BuildHomes(const FBharatUI& UI)
{
	if (!bHomesLoaded)
	{
		return UI.Para(BharatText::Get(TEXT("Common.Loading")));
	}
	TArray<FBharatItem> Rows;
	for (const FHome& Home : Homes)
	{
		const FText Price = BharatText::Rupees(Home.Price);
		UWidget* Action = nullptr;
		if (Home.bMine && Home.bRoom)
		{
			Action = UI.Button(BharatText::Get(TEXT("Home.PayRent")), [this, Home, Price]() { HomeAction(TEXT("property_pay_rent"), Home, BharatText::Format(TEXT("Home.RentQuestion"), Price)); });
		}
		else if (Home.bMine && Home.TaxDue > 0)
		{
			const FText Tax = BharatText::Rupees(Home.TaxDue);
			Action = UI.Button(BharatText::Get(TEXT("Home.PayTax")), [this, Home, Tax]() { HomeAction(TEXT("property_pay_tax"), Home, BharatText::Format(TEXT("Home.TaxQuestion"), Tax)); });
		}
		else if (Home.bMine || Home.bTaken)
		{
			Action = UI.Section(BharatText::Get(Home.bMine ? TEXT("Home.Yours") : TEXT("Home.Taken")), Home.bMine ? EBharatUIColour::Teal : EBharatUIColour::Muted);
		}
		else
		{
			Action = UI.Button(BharatText::Get(Home.bRoom ? TEXT("Home.Rent") : TEXT("Home.Buy")), [this, Home, Price]()
			{
				HomeAction(Home.bRoom ? TEXT("property_rent_room") : TEXT("property_buy_flat"), Home, BharatText::Format(Home.bRoom ? TEXT("Home.RentQuestion") : TEXT("Home.BuyQuestion"), Price));
			}, EBharatButtonStyle::Primary, 44.f, Pending == 0);
		}
		Rows.Add(UI.Box(UI.Row({
			FBharatItem(UI.Column({ UI.Text(FText::FromString(Home.Name), 15.f, EBharatUIColour::Paper, true),
				UI.Small(BharatText::Format(Home.bRoom ? TEXT("Home.RoomFacts") : TEXT("Home.FlatFacts"), BharatText::Get(TEXT("Zone.") + Home.Zone), Price, Home.MinLevel)) }, 2.f), 1.f),
			FBharatItem(Action, 0.f, HAlign_Right, VAlign_Center) })));
	}
	return UI.Column(Rows);
}

void FBharatChallan::Parse(const FJsonObject& Payload, TArray<FBharatChallan>& Out)
{
	Out.Reset();
	for (const FJsonObject* Item : ObjectsIn(Payload, TEXT("challans")))
	{
		FBharatChallan& Each = Out.AddDefaulted_GetRef();
		Each.Id = BharatBackendJson::GetString(*Item, TEXT("id"));
		Each.OffenceId = BharatBackendJson::GetString(*Item, TEXT("offence_id"));
		Each.Amount = BharatBackendJson::GetInt64(*Item, TEXT("amount"));
		Each.bPaid = BharatBackendJson::GetInt64(*Item, TEXT("paid_ms")) > 0;
		Each.bOverdue = BharatBackendJson::GetBool(*Item, TEXT("overdue"));
		Each.bCourt = BharatBackendJson::GetBool(*Item, TEXT("court_referred"));
	}
}

TArray<FString> FBharatChallan::Payable(const TArray<FBharatChallan>& All, int64& OutTotal)
{
	TArray<FString> Ids;
	OutTotal = 0;
	for (const FBharatChallan& Each : All)
	{
		if (!Each.bPaid && Ids.Num() < MaxChallansPerCall)
		{
			Ids.Add(Each.Id);
			OutTotal += Each.Amount;
		}
	}
	return Ids;
}

void UBharatKaagazApp::OnShown()
{
	Load();
}

void UBharatKaagazApp::Load()
{
	CallRpc(TEXT("inventory_list"), CharacterPayload(), [this](const FJsonObject& Reply)
	{
		Papers.Reset();
		if (const TSharedPtr<FJsonObject> Licence = BharatBackendJson::GetObject(Reply, TEXT("licence")))
		{
			LicenceStatus = BharatBackendJson::GetString(*Licence, TEXT("status"));
			for (const FJsonObject* Class : ObjectsIn(*Licence, TEXT("classes")))
			{
				const FText Name = BharatText::Get(TEXT("Licence.") + BharatBackendJson::GetString(*Class, TEXT("licence_class")));
				const bool bLearner = BharatBackendJson::GetString(*Class, TEXT("kind")) == TEXT("learner");
				Papers.Add({ BharatText::Get(TEXT("Papers.Licence")), bLearner ? BharatText::Format(TEXT("Papers.Learner"), Name) : Name, LicenceStatus == TEXT("valid") });
			}
		}
		for (const FJsonObject* Vehicle : ObjectsIn(Reply, TEXT("vehicles")))
		{
			const FText Plate = FText::FromString(BharatBackendJson::GetString(*Vehicle, TEXT("plate")));
			Papers.Add({ BharatText::Get(TEXT("Papers.Registration")), Plate, true });
			auto Add = [this, Vehicle, &Plate](const TCHAR* Field, const TCHAR* Key)
			{
				const TSharedPtr<FJsonObject> Paper = BharatBackendJson::GetObject(*Vehicle, Field);
				if (Paper.IsValid() && BharatBackendJson::GetBool(*Paper, TEXT("required")))
				{
					Papers.Add({ BharatText::Get(Key), Plate, BharatBackendJson::GetBool(*Paper, TEXT("valid")) });
				}
			};
			Add(TEXT("insurance"), TEXT("Papers.Insurance"));
			Add(TEXT("puc"), TEXT("Papers.Puc"));
		}
		for (const FJsonObject* Document : ObjectsIn(Reply, TEXT("documents")))
		{
			const UBharatContentSubsystem* Content = Sub<UBharatContentSubsystem>();
			const FName Id(*BharatBackendJson::GetString(*Document, TEXT("doc")));
			Papers.Add({ ItemName(this, Content, Id), FText::GetEmpty(), BharatBackendJson::GetBool(*Document, TEXT("valid")) });
		}
		bLoaded = true;
		Redraw();
	});
	CallRpc(TEXT("challan_list"), CharacterPayload(), [this](const FJsonObject& Reply)
	{
		FBharatChallan::Parse(Reply, Challans);
		Redraw();
	});
}

UWidget* UBharatKaagazApp::BuildApp(const FBharatUI& UI)
{
	TArray<UWidget*> Cards;
	for (const FPaper& Paper : Papers)
	{
		const EBharatUIColour Mark = Paper.bValid ? EBharatUIColour::Teal : EBharatUIColour::Saffron;
		Cards.Add(UI.Sized(UI.Box(UI.Column({
			UI.Section(BharatText::Format(TEXT("Kaagaz.State"), Paper.Kind, BharatText::Get(Paper.bValid ? TEXT("Papers.Valid") : TEXT("Papers.Expired"))), Mark),
			UI.Text(Paper.Detail, 15.f, EBharatUIColour::Paper, true) }, 3.f), EBharatUIColour::Card, 10.f, FMargin(12.f, 10.f), Paper.bValid ? EBharatUIColour::Clear : Mark, 1.5f), 218.f));
	}
	TArray<FBharatItem> Left;
	if (LicenceStatus == TEXT("suspended") || LicenceStatus == TEXT("renewal_required"))
	{
		Left.Add(UI.Para(BharatText::Get(TEXT("Kaagaz.Licence.") + LicenceStatus), EBharatUIColour::Siren));
	}
	Left.Add(Cards.Num() > 0 ? static_cast<UWidget*>(UI.Wrap(Cards, 10.f)) : UI.Para(BharatText::Get(bLoaded ? TEXT("Kaagaz.None") : TEXT("Common.Loading"))));

	int64 Total = 0;
	const TArray<FString> Ids = FBharatChallan::Payable(Challans, Total);
	TArray<FBharatItem> Right = { UI.Section(BharatText::Format(TEXT("Kaagaz.Unpaid"), Ids.Num()), Ids.Num() > 0 ? EBharatUIColour::Siren : EBharatUIColour::Teal) };
	for (const FBharatChallan& Challan : Challans)
	{
		if (Challan.bPaid)
		{
			continue;
		}
		TArray<FBharatItem> Lines = { UI.Para(BharatText::Get(TEXT("Offence.") + Challan.OffenceId), EBharatUIColour::Paper) };
		if (Challan.bOverdue || Challan.bCourt)
		{
			Lines.Add(UI.Small(BharatText::Get(Challan.bCourt ? TEXT("Kaagaz.Court") : TEXT("Kaagaz.Overdue")), EBharatUIColour::Saffron, true));
		}
		Right.Add(UI.Row({ FBharatItem(UI.Column(Lines, 1.f), 1.f), UI.Text(BharatText::Rupees(Challan.Amount), 15.f, EBharatUIColour::Paper, true) }));
	}
	Right.Add(UI.Small(BharatText::Get(TEXT("Kaagaz.Note"))));
	if (Ids.Num() > 0)
	{
		Right.Add(UI.Choice(BharatText::Get(TEXT("Pay.From")), { BharatText::Get(TEXT("Pay.Bank")), BharatText::Get(TEXT("Pay.Cash")) }, bFromCash ? 1 : 0, [this](int32 Pick) { bFromCash = Pick == 1; Redraw(); }));
		Right.Add(UI.Button(BharatText::Format(TEXT("Kaagaz.Pay"), BharatText::Rupees(Total)), [this, Ids]()
		{
			const TSharedRef<FJsonObject> Payload = CharacterPayload();
			TArray<TSharedPtr<FJsonValue>> List;
			for (const FString& Id : Ids)
			{
				List.Add(MakeShared<FJsonValueString>(Id));
			}
			Payload->SetArrayField(TEXT("challan_ids"), List);
			Payload->SetStringField(TEXT("pay_from"), bFromCash ? TEXT("cash") : TEXT("bank"));
			AddKey(Payload);
			CallRpc(TEXT("challan_pay"), Payload, [this](const FJsonObject&)
			{
				SetStatus(BharatText::Get(TEXT("Kaagaz.Paid")), false);
				Load();
			});
		}, EBharatButtonStyle::Primary, 44.f, Pending == 0));
	}
	return UI.Row({ FBharatItem(MainScroll(UI, UI.Column(Left)), 1.f), FBharatItem(UI.Sized(UI.Scroll(UI.Box(UI.Column(Right))), 300.f)) }, 16.f);
}

void UBharatFoodApp::OnShown()
{
	LoadBag();
}

void UBharatFoodApp::LoadBag()
{
	CallRpc(TEXT("inventory_list"), CharacterPayload(), [this](const FJsonObject& Reply)
	{
		Bag.Reset();
		const UBharatContentSubsystem* Content = Sub<UBharatContentSubsystem>();
		for (const FJsonObject* Item : ObjectsIn(Reply, TEXT("items")))
		{
			FHeld Held;
			Held.Id = FName(*BharatBackendJson::GetString(*Item, TEXT("item_id")));
			Held.Quantity = static_cast<int32>(BharatBackendJson::GetInt64(*Item, TEXT("quantity")));
			const FBharatPriceRow* Price = PriceOf(Content, Held.Id);
			if (Held.Quantity > 0 && Price && !EffectsText(*Price).IsEmpty())
			{
				Bag.Add(Held);
			}
		}
		Redraw();
	});
}

UWidget* UBharatFoodApp::BuildApp(const FBharatUI& UI)
{
	const UBharatContentSubsystem* Content = Sub<UBharatContentSubsystem>();
	TArray<FBharatItem> Rows = { FBharatItem(UI.Row({
		UI.Button(BharatText::Get(TEXT("Food.Menu")), [this]() { bShowBag = false; Redraw(); }, bShowBag ? EBharatButtonStyle::Outline : EBharatButtonStyle::Selected),
		UI.Button(BharatText::Format(TEXT("Food.Bag"), Bag.Num()), [this]() { bShowBag = true; Redraw(); }, bShowBag ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline) }), 0.f, HAlign_Left) };
	auto Line = [&UI](const FText& Name, const FText& Under, UWidget* Action)
	{
		return UI.Box(UI.Row({ FBharatItem(UI.Column({ UI.Text(Name, 15.f, EBharatUIColour::Paper, true), UI.Small(Under) }, 2.f), 1.f), FBharatItem(Action, 0.f, HAlign_Right, VAlign_Center) }));
	};
	if (bShowBag)
	{
		for (const FHeld& Held : Bag)
		{
			const FBharatPriceRow* Price = PriceOf(Content, Held.Id);
			const FName Id = Held.Id;
			Rows.Add(Line(BharatText::Format(TEXT("Food.Held"), ItemName(this, Content, Id), Held.Quantity), Price ? EffectsText(*Price) : FText::GetEmpty(), UI.Button(BharatText::Get(TEXT("Food.Eat")), [this, Id]()
			{
				const ABharatCharacter* Me = GetBharatCharacter();
				if (Me && Me->GetNeeds())
				{
					Me->GetNeeds()->ServerConsumeItem(Id);
					if (FHeld* Mine = Bag.FindByPredicate([Id](const FHeld& Each) { return Each.Id == Id; }); Mine && --Mine->Quantity <= 0)
					{
						Bag.RemoveAll([](const FHeld& Each) { return Each.Quantity <= 0; });
					}
					Redraw();
				}
			}, EBharatButtonStyle::Primary)));
		}
		if (Bag.Num() == 0)
		{
			Rows.Add(UI.Para(BharatText::Get(TEXT("Food.EmptyBag"))));
		}
		return MainScroll(UI, UI.Column(Rows));
	}
	const UDataTable* Shops = Content ? Content->GetTable(BharatEconomyTables::Shops) : nullptr;
	if (Shops)
	{
		Shops->ForeachRow<FBharatShopRow>(TEXT("Food"), [this, &UI, &Rows, &Line, Content](const FName& ShopId, const FBharatShopRow& Shop)
		{
			if (FName(*Shop.Type) != FoodShopType)
			{
				return;
			}
			Rows.Add(UI.Section(FText::FromString(Shop.DisplayName)));
			for (const FString& ItemId : Shop.Items)
			{
				const FName Id(*ItemId);
				const FBharatPriceRow* Price = PriceOf(Content, Id);
				double Unit = 0.0;
				if (!Price || !BharatEconomy::GetUnitPrice(Content, Shop, Id, Unit))
				{
					continue;
				}
				const int64 Total = BharatEconomy::ExpectedTotal(Unit, 1, Shop.PriceModifierPercent);
				Rows.Add(Line(FText::FromString(Price->DisplayName), EffectsText(*Price), UI.Button(BharatText::Rupees(Total), [this, ShopId, Id]()
				{
					if (UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>())
					{
						Economy->BuyItem(ShopId, Id, 1, EBharatCurrency::Bank, FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
						{
							SetStatus(Result.bOk ? BharatText::Get(TEXT("Food.Bought")) : BharatText::Reason(Result.Reason), !Result.bOk);
							LoadBag();
						}));
					}
				}, EBharatButtonStyle::Primary)));
			}
		});
	}
	return MainScroll(UI, UI.Column(Rows));
}

void UBharatShopScreen::OnShown()
{
	Quantities.Reset();
	Vehicles.Reset();
	const UBharatContentSubsystem* Content = Sub<UBharatContentSubsystem>();
	const FBharatShopRow* Shop = Content ? Content->FindRow<FBharatShopRow>(BharatEconomyTables::Shops, FName(*Argument)) : nullptr;
	if (Shop && (Shop->Type == TEXT("documents") || Shop->Type == TEXT("fuel")))
	{
		// Insurance and pollution certificates belong to one vehicle, so the player picks which.
		CallRpc(TEXT("inventory_list"), CharacterPayload(), [this](const FJsonObject& Reply)
		{
			int32 Slots = 0;
			FBharatOwnedVehicle::Parse(Reply, Vehicles, Slots);
			Redraw();
		});
	}
}

void UBharatShopScreen::Buy(FName ItemId, const FString& VehicleId)
{
	UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>();
	if (!Economy)
	{
		return;
	}
	const FName ShopId(*Argument);
	const int32 Quantity = FMath::Max(1, Quantities.FindRef(ItemId));
	const EBharatCurrency From = bFromBank ? EBharatCurrency::Bank : EBharatCurrency::Cash;
	if (!VehicleId.IsEmpty())
	{
		int64 Total = 0;
		const EBharatPurchaseBlock Block = Economy->CheckPurchase(ShopId, ItemId, 1, From, Total);
		if (Block != EBharatPurchaseBlock::None)
		{
			SetStatus(BharatText::Reason(StaticEnum<EBharatPurchaseBlock>()->GetNameStringByValue(static_cast<int64>(Block))), true);
			return;
		}
		const TSharedRef<FJsonObject> Payload = CharacterPayload();
		Payload->SetStringField(TEXT("shop_id"), Argument);
		Payload->SetStringField(TEXT("item_id"), ItemId.ToString());
		Payload->SetNumberField(TEXT("quantity"), 1);
		Payload->SetStringField(TEXT("pay_from"), bFromBank ? TEXT("bank") : TEXT("cash"));
		Payload->SetNumberField(TEXT("expected_total"), static_cast<double>(Total));
		Payload->SetStringField(TEXT("vehicle_id"), VehicleId);
		AddKey(Payload);
		CallRpc(TEXT("shop_buy"), Payload, [this](const FJsonObject&) { SetStatus(BharatText::Get(TEXT("Shop.Bought")), false); });
		return;
	}
	Economy->BuyItem(ShopId, ItemId, Quantity, From, FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		// garage_full and the other refusals each have their own sentence in the string table.
		SetStatus(Result.bOk ? BharatText::Get(TEXT("Shop.Bought")) : BharatText::Reason(Result.Reason), !Result.bOk);
		Redraw();
	}));
}

UWidget* UBharatShopScreen::BuildApp(const FBharatUI& UI)
{
	const UBharatContentSubsystem* Content = Sub<UBharatContentSubsystem>();
	const FBharatShopRow* Shop = Content && !Argument.IsEmpty() ? Content->FindRow<FBharatShopRow>(BharatEconomyTables::Shops, FName(*Argument)) : nullptr;
	if (!Shop)
	{
		return UI.Para(BharatText::Reason(TEXT("shop_not_found")));
	}
	const bool bVehicles = Shop->Type == TEXT("vehicles");
	const UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>();
	const FBharatWallet Wallet = Economy ? Economy->GetWallet() : FBharatWallet();
	TArray<FBharatItem> Rows = {
		UI.Heading(FText::FromString(Shop->DisplayName), 28.f),
		UI.Choice(BharatText::Get(TEXT("Pay.From")), { BharatText::Format(TEXT("Shop.Cash"), BharatText::Rupees(Wallet.Cash)), BharatText::Format(TEXT("Shop.Bank"), BharatText::Rupees(Wallet.Bank)) }, bFromBank ? 1 : 0, [this](int32 Pick) { bFromBank = Pick == 1; Redraw(); }) };
	for (const FString& ItemText : Shop->Items)
	{
		const FName Id(*ItemText);
		const FBharatPriceRow* Price = PriceOf(Content, Id);
		double Unit = 0.0;
		// Fuel and repairs are sold at the pump and the garage, where the vehicle is.
		if (ItemText.StartsWith(TEXT("fuel_")) || ItemText.StartsWith(TEXT("svc_")) || !BharatEconomy::GetUnitPrice(Content, *Shop, Id, Unit))
		{
			continue;
		}
		const int32 Quantity = FMath::Max(1, Quantities.FindRef(Id));
		const bool bSingle = bVehicles || ItemText.StartsWith(TEXT("doc_")) || ItemText.StartsWith(TEXT("wpn_"));
		const int64 Total = BharatEconomy::ExpectedTotal(Unit, bSingle ? 1 : Quantity, Shop->PriceModifierPercent);
		const FText Name = ItemName(this, Content, Id);
		TArray<FBharatItem> Side;
		if (!bSingle)
		{
			Side.Add(UI.Button(INVTEXT("-"), [this, Id, Quantity]() { Quantities.Add(Id, FMath::Max(1, Quantity - 1)); Redraw(); }));
			Side.Add(FBharatItem(UI.Text(FText::AsNumber(Quantity), 15.f, EBharatUIColour::Paper, true), 0.f, HAlign_Center, VAlign_Center));
			Side.Add(UI.Button(INVTEXT("+"), [this, Id, Quantity]() { Quantities.Add(Id, FMath::Min(50, Quantity + 1)); Redraw(); }));
		}
		TArray<const FBharatOwnedVehicle*> For;
		for (const FBharatOwnedVehicle& Vehicle : Vehicles)
		{
			const FBharatVehicleRow* Row = FBharatVehicleStatics::FindVehicle(this, FName(*Vehicle.Row));
			if (Row && (Row->InsuranceItem == ItemText || Row->PucItem == ItemText))
			{
				For.Add(&Vehicle);
			}
		}
		const bool bNeedsVehicle = ItemText.StartsWith(TEXT("doc_insurance")) || ItemText.StartsWith(TEXT("doc_puc"));
		if (bNeedsVehicle)
		{
			for (const FBharatOwnedVehicle* Vehicle : For)
			{
				const FString VehicleId = Vehicle->Id;
				Side.Add(UI.Button(FText::FromString(Vehicle->Plate), [this, Id, VehicleId, Name, Total]()
				{
					Confirm(Name, BharatText::Format(TEXT("Shop.Question"), BharatText::Rupees(Total)), BharatText::Get(TEXT("Pay.Pay")), [this, Id, VehicleId]() { Buy(Id, VehicleId); });
				}, EBharatButtonStyle::Primary, 44.f, Pending == 0));
			}
			if (For.Num() == 0)
			{
				Side.Add(UI.Small(BharatText::Get(TEXT("Shop.NoVehicleForThis"))));
			}
		}
		else
		{
			Side.Add(UI.Button(BharatText::Get(TEXT("Shop.Buy")), [this, Id, Name, Total, bVehicles]()
			{
				if (bVehicles)
				{
					Confirm(Name, BharatText::Format(TEXT("Shop.Question"), BharatText::Rupees(Total)), BharatText::Get(TEXT("Pay.Pay")), [this, Id]() { Buy(Id, FString()); });
				}
				else
				{
					Buy(Id, FString());
				}
			}, EBharatButtonStyle::Primary));
		}
		TArray<FBharatItem> Lines = { UI.Text(Name, 15.f, EBharatUIColour::Paper, true), UI.Text(BharatText::Rupees(Total), 14.f, EBharatUIColour::Saffron, true) };
		if (Price && !EffectsText(*Price).IsEmpty())
		{
			Lines.Add(UI.Small(EffectsText(*Price)));
		}
		Rows.Add(UI.Box(UI.Row({ FBharatItem(UI.Column(Lines, 2.f), 1.f), FBharatItem(UI.Row(Side, 6.f), 0.f, HAlign_Right, VAlign_Center) })));
	}
	return MainScroll(UI, UI.Column(Rows));
}
