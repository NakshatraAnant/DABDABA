// See DabdabaMoneyApps.h.

#include "UI/Apps/DabdabaMoneyApps.h"

#include "Backend/DabdabaBackendJson.h"
#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaNeedsComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Core/DabdabaSettings.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "UI/DabdabaClientSettings.h"
#include "UI/DabdabaUIManager.h"
#include "Vehicles/DabdabaVehicleTypes.h"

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

	const FDabdabaPriceRow* PriceOf(const UDabdabaContentSubsystem* Content, FName ItemId)
	{
		const UDataTable* Table = Content ? Content->GetTable(DabdabaEconomyTables::Prices) : nullptr;
		return Table ? Table->FindRow<FDabdabaPriceRow>(ItemId, TEXT("Shop"), false) : nullptr;
	}

	FText ItemName(const UObject* Context, const UDabdabaContentSubsystem* Content, FName ItemId)
	{
		if (const FDabdabaPriceRow* Price = PriceOf(Content, ItemId))
		{
			return DabdabaText::RowName(ItemId, FText::FromString(Price->DisplayName));
		}
		const FDabdabaVehicleRow* Vehicle = FDabdabaVehicleStatics::FindVehicle(Context, ItemId);
		return Vehicle ? DabdabaText::RowName(ItemId, Vehicle->DisplayName) : FText::FromName(ItemId);
	}

	/** "Filling and refreshing" in numbers: what a snack does, before paying for it. */
	FText EffectsText(const FDabdabaPriceRow& Row)
	{
		TArray<FString> Parts;
		auto Add = [&Parts](const TCHAR* Key, float Value)
		{
			if (!FMath::IsNearlyZero(Value))
			{
				Parts.Add(FString::Printf(TEXT("%s %+d"), *DabdabaText::Get(Key).ToString(), FMath::RoundToInt(Value)));
			}
		};
		Add(TEXT("Need.hunger"), Row.EffectsHunger);
		Add(TEXT("Need.thirst"), Row.EffectsThirst);
		Add(TEXT("Need.energy"), Row.EffectsEnergy);
		Add(TEXT("Need.hygiene"), Row.EffectsHygiene);
		return FText::FromString(FString::Join(Parts, TEXT("  ")));
	}
}

void UDabdabaBankApp::OnShown()
{
	if (UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>())
	{
		Economy->OnWalletChanged.AddUniqueDynamic(this, &UDabdabaBankApp::HandleWallet);
		Economy->RefreshWallet();
	}
}

void UDabdabaBankApp::HandleWallet(const FDabdabaWallet&)
{
	Redraw();
}

void UDabdabaBankApp::Move(const TCHAR* RpcId)
{
	if (Amount <= 0)
	{
		SetStatus(DabdabaText::Reason(TEXT("bad_amount")), true);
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
		const int64 Fee = DabdabaBackendJson::GetInt64(Reply, TEXT("fee"));
		SetStatus(Fee > 0 ? DabdabaText::Format(TEXT("Bank.DoneFee"), DabdabaText::Rupees(Fee)) : DabdabaText::Get(TEXT("Bank.Done")), false);
		Amount = 0;
		Redraw();
	});
}

UWidget* UDabdabaBankApp::BuildApp(const FDabdabaUI& UI)
{
	UWidget* Tabs = UI.Row({
		UI.Button(DabdabaText::Get(TEXT("Bank.Money")), [this]() { bHomes = false; Redraw(); }, bHomes ? EDabdabaButtonStyle::Outline : EDabdabaButtonStyle::Selected),
		UI.Button(DabdabaText::Get(TEXT("Bank.Homes")), [this]() { bHomes = true; if (!bHomesLoaded) { LoadHomes(); } Redraw(); }, bHomes ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline) });
	return UI.Column({ FDabdabaItem(Tabs, 0.f, HAlign_Left), FDabdabaItem(MainScroll(UI, bHomes ? BuildHomes(UI) : BuildMoney(UI)), 1.f) });
}

UWidget* UDabdabaBankApp::BuildMoney(const FDabdabaUI& UI)
{
	const UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>();
	const FDabdabaWallet Wallet = Economy ? Economy->GetWallet() : FDabdabaWallet();
	auto Tile = [&UI](const TCHAR* Key, const FText& Value)
	{
		return FDabdabaItem(UI.Box(UI.Column({ UI.Small(DabdabaText::Get(Key)), UI.Heading(Value, 26.f) }, 0.f)), 1.f);
	};
	const bool bIdle = Pending == 0;
	TArray<FDabdabaItem> Rows = {
		UI.Row({ Tile(TEXT("Bank.Balance"), DabdabaText::Rupees(Wallet.Bank)), Tile(TEXT("Bank.Cash"), DabdabaText::Rupees(Wallet.Cash)), Tile(TEXT("Bank.Gold"), DabdabaText::Gold(Wallet.Gold)) }),
		UI.Input(DabdabaText::Get(TEXT("Bank.Amount")), Amount > 0 ? FString::Printf(TEXT("%lld"), Amount) : FString(), [this](const FString& Text) { Amount = FMath::Max<int64>(0, FCString::Atoi64(*Text)); }, 9),
		UI.Row({ FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Bank.Deposit")), [this]() { Move(TEXT("bank_deposit")); }, EDabdabaButtonStyle::Primary, 44.f, bIdle), 1.f),
			FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Bank.Withdraw")), [this]() { Move(TEXT("bank_withdraw")); }, EDabdabaButtonStyle::Outline, 44.f, bIdle), 1.f) }),
		UI.Section(DabdabaText::Get(TEXT("Bank.Send"))), UI.Small(DabdabaText::Get(TEXT("Bank.SendHelp"))) };
	const ADabdabaCharacter* Me = GetDabdabaCharacter();
	TArray<UWidget*> People;
	if (Me && GetWorld())
	{
		for (TActorIterator<ADabdabaCharacter> It(GetWorld()); It; ++It)
		{
			const ADabdabaPlayerState* State = *It != Me ? It->GetPlayerState<ADabdabaPlayerState>() : nullptr;
			if (!State || State->GetCharacterId().IsEmpty() || FVector::Dist(It->GetActorLocation(), Me->GetActorLocation()) > SendReachCm)
			{
				continue;
			}
			const FString Id = State->GetCharacterId();
			const FText Name = State->GetPublicName();
			People.Add(UI.Button(Name, [this, Id, Name]() { SendTo = Id; SendToName = Name; Redraw(); }, SendTo == Id ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline));
		}
	}
	Rows.Add(People.Num() > 0 ? static_cast<UWidget*>(UI.Wrap(People)) : UI.Small(DabdabaText::Get(TEXT("Bank.Nobody"))));
	if (!SendTo.IsEmpty())
	{
		Rows.Add(UI.Button(DabdabaText::Format(TEXT("Bank.SendTo"), SendToName), [this]()
		{
			if (Amount <= 0)
			{
				SetStatus(DabdabaText::Reason(TEXT("bad_amount")), true);
				return;
			}
			Confirm(DabdabaText::Get(TEXT("Bank.Send")), DabdabaText::Format(TEXT("Bank.SendConfirm"), DabdabaText::Rupees(Amount), SendToName), DabdabaText::Get(TEXT("Bank.SendYes")), [this]() { Move(TEXT("bank_transfer")); });
		}, EDabdabaButtonStyle::Primary, 44.f, bIdle));
	}
	Rows.Add(UI.Section(DabdabaText::Get(TEXT("Bank.Statement"))));
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Bank.ShowStatement")), [this]() { LoadStatement(false); }, EDabdabaButtonStyle::Outline, 44.f, bIdle));
	for (const FEntry& Entry : Entries)
	{
		const FText Money = DabdabaText::Format(Entry.Delta > 0 ? TEXT("Bank.In") : TEXT("Bank.Out"), DabdabaText::Rupees(FMath::Abs(Entry.Delta)));
		Rows.Add(UI.Box(UI.Row({ FDabdabaItem(UI.Column({ UI.Text(Entry.What, 15.f), UI.Small(DabdabaText::Format(Entry.bBank ? TEXT("Bank.EntryBank") : TEXT("Bank.EntryCash"), Entry.When)) }, 2.f), 1.f),
			FDabdabaItem(UI.Text(Money, 16.f, Entry.Delta > 0 ? EDabdabaUIColour::Teal : EDabdabaUIColour::Paper, true), 0.f, HAlign_Right, VAlign_Center) })));
	}
	if (bMoreEntries)
	{
		Rows.Add(UI.Button(DabdabaText::Get(TEXT("Bank.Older")), [this]() { LoadStatement(true); }, EDabdabaButtonStyle::Outline, 44.f, bIdle));
	}
	return UI.Column(Rows);
}

FText UDabdabaBankApp::ReasonText(const FString& Reason) const
{
	FString Kind = Reason;
	FString Detail;
	Reason.Split(TEXT(":"), &Kind, &Detail);
	const FString Key = TEXT("Ledger.") + Kind;
	const FText What = DabdabaText::Get(DabdabaText::Has(Key) ? Key : FString(TEXT("Ledger.other")));
	for (const TCHAR* Prefix : { TEXT("Name."), TEXT("Jobs.Name.") })
	{
		if (!Detail.IsEmpty() && DabdabaText::Has(Prefix + Detail))
		{
			return DabdabaText::Format(TEXT("Ledger.With"), What, DabdabaText::Get(Prefix + Detail));
		}
	}
	return What;
}

void UDabdabaBankApp::LoadStatement(bool bOlder)
{
	const TSharedRef<FJsonObject> Payload = CharacterPayload();
	if (bOlder && OldestEntry > 0)
	{
		Payload->SetNumberField(TEXT("before_id"), static_cast<double>(OldestEntry));
	}
	CallRpc(TEXT("bank_statement"), Payload, [this, bOlder](const FJsonObject& Reply)
	{
		constexpr int32 PageSize = 50;
		if (!bOlder)
		{
			Entries.Reset();
		}
		int32 Count = 0;
		for (const FJsonObject* Item : ObjectsIn(Reply, TEXT("entries")))
		{
			FEntry& Entry = Entries.AddDefaulted_GetRef();
			Entry.What = ReasonText(DabdabaBackendJson::GetString(*Item, TEXT("reason")));
			Entry.Delta = DabdabaBackendJson::GetInt64(*Item, TEXT("delta"));
			Entry.bBank = DabdabaBackendJson::GetString(*Item, TEXT("currency")) == TEXT("bank");
			const FDateTime Local = FDateTime::FromUnixTimestamp(DabdabaBackendJson::GetInt64(*Item, TEXT("created_ms")) / 1000) + FTimespan::FromMinutes(330);
			Entry.When = FText::AsDateTime(Local, EDateTimeStyle::Short, EDateTimeStyle::Short, FText::GetInvariantTimeZone());
			OldestEntry = DabdabaBackendJson::GetInt64(*Item, TEXT("id"));
			++Count;
		}
		bMoreEntries = Count == PageSize;
		if (Entries.Num() == 0)
		{
			SetStatus(DabdabaText::Get(TEXT("Bank.NoEntries")), false);
		}
		Redraw();
	});
}

void UDabdabaBankApp::LoadHomes()
{
	const UDabdabaClientSettings* Settings = Sub<UDabdabaClientSettings>();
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
			Home.Id = DabdabaBackendJson::GetString(*Item, TEXT("id"));
			Home.Name = DabdabaBackendJson::GetString(*Item, TEXT("name"));
			Home.Zone = DabdabaBackendJson::GetString(*Item, TEXT("zone"));
			Home.Price = DabdabaBackendJson::GetInt64(*Item, TEXT("price"));
			Home.MinLevel = static_cast<int32>(DabdabaBackendJson::GetInt64(*Item, TEXT("min_level")));
			Home.TaxDue = DabdabaBackendJson::GetInt64(*Item, TEXT("tax_due"));
			if (const TSharedPtr<FJsonObject> Owner = DabdabaBackendJson::GetObject(*Item, TEXT("owner")))
			{
				Home.bTaken = true;
				Home.bMine = DabdabaBackendJson::GetString(*Owner, TEXT("character_id")) == Me;
			}
		}
		for (const FJsonObject* Item : ObjectsIn(Reply, TEXT("rooms")))
		{
			FHome& Home = Homes.AddDefaulted_GetRef();
			Home.bRoom = true;
			Home.Id = DabdabaBackendJson::GetString(*Item, TEXT("id"));
			Home.Name = DabdabaBackendJson::GetString(*Item, TEXT("name"));
			Home.Zone = DabdabaBackendJson::GetString(*Item, TEXT("zone"));
			Home.Price = DabdabaBackendJson::GetInt64(*Item, TEXT("rent"));
			Home.MinLevel = static_cast<int32>(DabdabaBackendJson::GetInt64(*Item, TEXT("min_level")));
			Home.bTaken = DabdabaBackendJson::GetBool(*Item, TEXT("taken"));
			Home.bMine = DabdabaBackendJson::GetBool(*Item, TEXT("mine"));
		}
		Redraw();
	});
}

void UDabdabaBankApp::HomeAction(const TCHAR* RpcId, const FHome& Home, const FText& Question)
{
	const FString Id = Home.Id;
	const bool bRoom = Home.bRoom;
	const FString Rpc = RpcId;
	Confirm(FText::FromString(Home.Name), Question, DabdabaText::Get(TEXT("Pay.Pay")), [this, Id, bRoom, Rpc]()
	{
		const TSharedRef<FJsonObject> Payload = CharacterPayload();
		Payload->SetStringField(bRoom ? TEXT("room_id") : TEXT("flat_id"), Id);
		AddKey(Payload);
		CallRpc(Rpc, Payload, [this](const FJsonObject&)
		{
			SetStatus(DabdabaText::Get(TEXT("Bank.Done")), false);
			LoadHomes();
		});
	});
}

UWidget* UDabdabaBankApp::BuildHomes(const FDabdabaUI& UI)
{
	if (!bHomesLoaded)
	{
		return UI.Para(DabdabaText::Get(TEXT("Common.Loading")));
	}
	TArray<FDabdabaItem> Rows;
	for (const FHome& Home : Homes)
	{
		const FText Price = DabdabaText::Rupees(Home.Price);
		UWidget* Action = nullptr;
		if (Home.bMine && Home.bRoom)
		{
			Action = UI.Button(DabdabaText::Get(TEXT("Home.PayRent")), [this, Home, Price]() { HomeAction(TEXT("property_pay_rent"), Home, DabdabaText::Format(TEXT("Home.RentQuestion"), Price)); });
		}
		else if (Home.bMine && Home.TaxDue > 0)
		{
			const FText Tax = DabdabaText::Rupees(Home.TaxDue);
			Action = UI.Button(DabdabaText::Get(TEXT("Home.PayTax")), [this, Home, Tax]() { HomeAction(TEXT("property_pay_tax"), Home, DabdabaText::Format(TEXT("Home.TaxQuestion"), Tax)); });
		}
		else if (Home.bMine || Home.bTaken)
		{
			Action = UI.Section(DabdabaText::Get(Home.bMine ? TEXT("Home.Yours") : TEXT("Home.Taken")), Home.bMine ? EDabdabaUIColour::Teal : EDabdabaUIColour::Muted);
		}
		else
		{
			Action = UI.Button(DabdabaText::Get(Home.bRoom ? TEXT("Home.Rent") : TEXT("Home.Buy")), [this, Home, Price]()
			{
				HomeAction(Home.bRoom ? TEXT("property_rent_room") : TEXT("property_buy_flat"), Home, DabdabaText::Format(Home.bRoom ? TEXT("Home.RentQuestion") : TEXT("Home.BuyQuestion"), Price));
			}, EDabdabaButtonStyle::Primary, 44.f, Pending == 0);
		}
		Rows.Add(UI.Box(UI.Row({
			FDabdabaItem(UI.Column({ UI.Text(FText::FromString(Home.Name), 15.f, EDabdabaUIColour::Paper, true),
				UI.Small(DabdabaText::Format(Home.bRoom ? TEXT("Home.RoomFacts") : TEXT("Home.FlatFacts"), DabdabaText::Get(TEXT("Zone.") + Home.Zone), Price, Home.MinLevel)) }, 2.f), 1.f),
			FDabdabaItem(Action, 0.f, HAlign_Right, VAlign_Center) })));
	}
	return UI.Column(Rows);
}

void FDabdabaChallan::Parse(const FJsonObject& Payload, TArray<FDabdabaChallan>& Out)
{
	Out.Reset();
	for (const FJsonObject* Item : ObjectsIn(Payload, TEXT("challans")))
	{
		FDabdabaChallan& Each = Out.AddDefaulted_GetRef();
		Each.Id = DabdabaBackendJson::GetString(*Item, TEXT("id"));
		Each.OffenceId = DabdabaBackendJson::GetString(*Item, TEXT("offence_id"));
		Each.Amount = DabdabaBackendJson::GetInt64(*Item, TEXT("amount"));
		Each.bPaid = DabdabaBackendJson::GetInt64(*Item, TEXT("paid_ms")) > 0;
		Each.bOverdue = DabdabaBackendJson::GetBool(*Item, TEXT("overdue"));
		Each.bCourt = DabdabaBackendJson::GetBool(*Item, TEXT("court_referred"));
	}
}

TArray<FString> FDabdabaChallan::Payable(const TArray<FDabdabaChallan>& All, int64& OutTotal)
{
	TArray<FString> Ids;
	OutTotal = 0;
	for (const FDabdabaChallan& Each : All)
	{
		if (!Each.bPaid && Ids.Num() < MaxChallansPerCall)
		{
			Ids.Add(Each.Id);
			OutTotal += Each.Amount;
		}
	}
	return Ids;
}

void UDabdabaKaagazApp::OnShown()
{
	Load();
}

void UDabdabaKaagazApp::Load()
{
	CallRpc(TEXT("inventory_list"), CharacterPayload(), [this](const FJsonObject& Reply)
	{
		Papers.Reset();
		if (const TSharedPtr<FJsonObject> Licence = DabdabaBackendJson::GetObject(Reply, TEXT("licence")))
		{
			LicenceStatus = DabdabaBackendJson::GetString(*Licence, TEXT("status"));
			for (const FJsonObject* Class : ObjectsIn(*Licence, TEXT("classes")))
			{
				const FText Name = DabdabaText::Get(TEXT("Licence.") + DabdabaBackendJson::GetString(*Class, TEXT("licence_class")));
				const bool bLearner = DabdabaBackendJson::GetString(*Class, TEXT("kind")) == TEXT("learner");
				Papers.Add({ DabdabaText::Get(TEXT("Papers.Licence")), bLearner ? DabdabaText::Format(TEXT("Papers.Learner"), Name) : Name, LicenceStatus == TEXT("valid") });
			}
		}
		for (const FJsonObject* Vehicle : ObjectsIn(Reply, TEXT("vehicles")))
		{
			const FText Plate = FText::FromString(DabdabaBackendJson::GetString(*Vehicle, TEXT("plate")));
			Papers.Add({ DabdabaText::Get(TEXT("Papers.Registration")), Plate, true });
			auto Add = [this, Vehicle, &Plate](const TCHAR* Field, const TCHAR* Key)
			{
				const TSharedPtr<FJsonObject> Paper = DabdabaBackendJson::GetObject(*Vehicle, Field);
				if (Paper.IsValid() && DabdabaBackendJson::GetBool(*Paper, TEXT("required")))
				{
					Papers.Add({ DabdabaText::Get(Key), Plate, DabdabaBackendJson::GetBool(*Paper, TEXT("valid")) });
				}
			};
			Add(TEXT("insurance"), TEXT("Papers.Insurance"));
			Add(TEXT("puc"), TEXT("Papers.Puc"));
		}
		for (const FJsonObject* Document : ObjectsIn(Reply, TEXT("documents")))
		{
			const UDabdabaContentSubsystem* Content = Sub<UDabdabaContentSubsystem>();
			const FName Id(*DabdabaBackendJson::GetString(*Document, TEXT("doc")));
			Papers.Add({ ItemName(this, Content, Id), FText::GetEmpty(), DabdabaBackendJson::GetBool(*Document, TEXT("valid")) });
		}
		bLoaded = true;
		Redraw();
	});
	CallRpc(TEXT("challan_list"), CharacterPayload(), [this](const FJsonObject& Reply)
	{
		FDabdabaChallan::Parse(Reply, Challans);
		Redraw();
	});
}

UWidget* UDabdabaKaagazApp::BuildApp(const FDabdabaUI& UI)
{
	TArray<UWidget*> Cards;
	for (const FPaper& Paper : Papers)
	{
		const EDabdabaUIColour Mark = Paper.bValid ? EDabdabaUIColour::Teal : EDabdabaUIColour::Saffron;
		Cards.Add(UI.Sized(UI.Box(UI.Column({
			UI.Section(DabdabaText::Format(TEXT("Kaagaz.State"), Paper.Kind, DabdabaText::Get(Paper.bValid ? TEXT("Papers.Valid") : TEXT("Papers.Expired"))), Mark),
			UI.Text(Paper.Detail, 15.f, EDabdabaUIColour::Paper, true) }, 3.f), EDabdabaUIColour::Card, 10.f, FMargin(12.f, 10.f), Paper.bValid ? EDabdabaUIColour::Clear : Mark, 1.5f), 218.f));
	}
	TArray<FDabdabaItem> Left;
	if (LicenceStatus == TEXT("suspended") || LicenceStatus == TEXT("renewal_required"))
	{
		Left.Add(UI.Para(DabdabaText::Get(TEXT("Kaagaz.Licence.") + LicenceStatus), EDabdabaUIColour::Siren));
	}
	Left.Add(Cards.Num() > 0 ? static_cast<UWidget*>(UI.Wrap(Cards, 10.f)) : UI.Para(DabdabaText::Get(bLoaded ? TEXT("Kaagaz.None") : TEXT("Common.Loading"))));

	int64 Total = 0;
	const TArray<FString> Ids = FDabdabaChallan::Payable(Challans, Total);
	TArray<FDabdabaItem> Right = { UI.Section(DabdabaText::Format(TEXT("Kaagaz.Unpaid"), Ids.Num()), Ids.Num() > 0 ? EDabdabaUIColour::Siren : EDabdabaUIColour::Teal) };
	for (const FDabdabaChallan& Challan : Challans)
	{
		if (Challan.bPaid)
		{
			continue;
		}
		TArray<FDabdabaItem> Lines = { UI.Para(DabdabaText::Get(TEXT("Offence.") + Challan.OffenceId), EDabdabaUIColour::Paper) };
		if (Challan.bOverdue || Challan.bCourt)
		{
			Lines.Add(UI.Small(DabdabaText::Get(Challan.bCourt ? TEXT("Kaagaz.Court") : TEXT("Kaagaz.Overdue")), EDabdabaUIColour::Saffron, true));
		}
		Right.Add(UI.Row({ FDabdabaItem(UI.Column(Lines, 1.f), 1.f), UI.Text(DabdabaText::Rupees(Challan.Amount), 15.f, EDabdabaUIColour::Paper, true) }));
	}
	Right.Add(UI.Small(DabdabaText::Get(TEXT("Kaagaz.Note"))));
	if (Ids.Num() > 0)
	{
		Right.Add(UI.Choice(DabdabaText::Get(TEXT("Pay.From")), { DabdabaText::Get(TEXT("Pay.Bank")), DabdabaText::Get(TEXT("Pay.Cash")) }, bFromCash ? 1 : 0, [this](int32 Pick) { bFromCash = Pick == 1; Redraw(); }));
		Right.Add(UI.Button(DabdabaText::Format(TEXT("Kaagaz.Pay"), DabdabaText::Rupees(Total)), [this, Ids]()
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
				SetStatus(DabdabaText::Get(TEXT("Kaagaz.Paid")), false);
				Load();
			});
		}, EDabdabaButtonStyle::Primary, 44.f, Pending == 0));
	}
	return UI.Row({ FDabdabaItem(MainScroll(UI, UI.Column(Left)), 1.f), FDabdabaItem(UI.Sized(UI.Scroll(UI.Box(UI.Column(Right))), 300.f)) }, 16.f);
}

void UDabdabaFoodApp::OnShown()
{
	LoadBag();
}

void UDabdabaFoodApp::LoadBag()
{
	CallRpc(TEXT("inventory_list"), CharacterPayload(), [this](const FJsonObject& Reply)
	{
		Bag.Reset();
		const UDabdabaContentSubsystem* Content = Sub<UDabdabaContentSubsystem>();
		for (const FJsonObject* Item : ObjectsIn(Reply, TEXT("items")))
		{
			FHeld Held;
			Held.Id = FName(*DabdabaBackendJson::GetString(*Item, TEXT("item_id")));
			Held.Quantity = static_cast<int32>(DabdabaBackendJson::GetInt64(*Item, TEXT("quantity")));
			const FDabdabaPriceRow* Price = PriceOf(Content, Held.Id);
			if (Held.Quantity > 0 && Price && !EffectsText(*Price).IsEmpty())
			{
				Bag.Add(Held);
			}
		}
		Redraw();
	});
}

UWidget* UDabdabaFoodApp::BuildApp(const FDabdabaUI& UI)
{
	const UDabdabaContentSubsystem* Content = Sub<UDabdabaContentSubsystem>();
	TArray<FDabdabaItem> Rows = { FDabdabaItem(UI.Row({
		UI.Button(DabdabaText::Get(TEXT("Food.Menu")), [this]() { bShowBag = false; Redraw(); }, bShowBag ? EDabdabaButtonStyle::Outline : EDabdabaButtonStyle::Selected),
		UI.Button(DabdabaText::Format(TEXT("Food.Bag"), Bag.Num()), [this]() { bShowBag = true; Redraw(); }, bShowBag ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline) }), 0.f, HAlign_Left) };
	auto Line = [&UI](const FText& Name, const FText& Under, UWidget* Action)
	{
		return UI.Box(UI.Row({ FDabdabaItem(UI.Column({ UI.Text(Name, 15.f, EDabdabaUIColour::Paper, true), UI.Small(Under) }, 2.f), 1.f), FDabdabaItem(Action, 0.f, HAlign_Right, VAlign_Center) }));
	};
	if (bShowBag)
	{
		for (const FHeld& Held : Bag)
		{
			const FDabdabaPriceRow* Price = PriceOf(Content, Held.Id);
			const FName Id = Held.Id;
			Rows.Add(Line(DabdabaText::Format(TEXT("Food.Held"), ItemName(this, Content, Id), Held.Quantity), Price ? EffectsText(*Price) : FText::GetEmpty(), UI.Button(DabdabaText::Get(TEXT("Food.Eat")), [this, Id]()
			{
				const ADabdabaCharacter* Me = GetDabdabaCharacter();
				if (Me && Me->GetNeeds())
				{
					Me->GetNeeds()->ServerConsumeItem(Id);
					if (FHeld* Mine = Bag.FindByPredicate([Id](const FHeld& Each) { return Each.Id == Id; }); Mine && --Mine->Quantity <= 0)
					{
						Bag.RemoveAll([](const FHeld& Each) { return Each.Quantity <= 0; });
					}
					Redraw();
				}
			}, EDabdabaButtonStyle::Primary)));
		}
		if (Bag.Num() == 0)
		{
			Rows.Add(UI.Para(DabdabaText::Get(TEXT("Food.EmptyBag"))));
		}
		return MainScroll(UI, UI.Column(Rows));
	}
	const UDataTable* Shops = Content ? Content->GetTable(DabdabaEconomyTables::Shops) : nullptr;
	if (Shops)
	{
		Shops->ForeachRow<FDabdabaShopRow>(TEXT("Food"), [this, &UI, &Rows, &Line, Content](const FName& ShopId, const FDabdabaShopRow& Shop)
		{
			if (FName(*Shop.Type) != FoodShopType)
			{
				return;
			}
			Rows.Add(UI.Section(DabdabaText::RowName(FName(*Shop.Id), FText::FromString(Shop.DisplayName))));
			for (const FString& ItemId : Shop.Items)
			{
				const FName Id(*ItemId);
				const FDabdabaPriceRow* Price = PriceOf(Content, Id);
				double Unit = 0.0;
				if (!Price || !DabdabaEconomy::GetUnitPrice(Content, Shop, Id, Unit))
				{
					continue;
				}
				const int64 Total = DabdabaEconomy::ExpectedTotal(Unit, 1, Shop.PriceModifierPercent);
				Rows.Add(Line(DabdabaText::RowName(FName(*Price->Id), FText::FromString(Price->DisplayName)), EffectsText(*Price), UI.Button(DabdabaText::Rupees(Total), [this, ShopId, Id]()
				{
					if (UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>())
					{
						Economy->BuyItem(ShopId, Id, 1, EDabdabaCurrency::Bank, FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
						{
							SetStatus(Result.bOk ? DabdabaText::Get(TEXT("Food.Bought")) : DabdabaText::Reason(Result.Reason), !Result.bOk);
							LoadBag();
						}));
					}
				}, EDabdabaButtonStyle::Primary)));
			}
		});
	}
	return MainScroll(UI, UI.Column(Rows));
}

void UDabdabaShopScreen::OnShown()
{
	Quantities.Reset();
	Vehicles.Reset();
	const UDabdabaContentSubsystem* Content = Sub<UDabdabaContentSubsystem>();
	const FDabdabaShopRow* Shop = Content ? Content->FindRow<FDabdabaShopRow>(DabdabaEconomyTables::Shops, FName(*Argument)) : nullptr;
	if (Shop && (Shop->Type == TEXT("documents") || Shop->Type == TEXT("fuel")))
	{
		// Insurance and pollution certificates belong to one vehicle, so the player picks which.
		CallRpc(TEXT("inventory_list"), CharacterPayload(), [this](const FJsonObject& Reply)
		{
			int32 Slots = 0;
			FDabdabaOwnedVehicle::Parse(Reply, Vehicles, Slots);
			Redraw();
		});
	}
}

void UDabdabaShopScreen::Buy(FName ItemId, const FString& VehicleId)
{
	UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>();
	if (!Economy)
	{
		return;
	}
	const FName ShopId(*Argument);
	const int32 Quantity = FMath::Max(1, Quantities.FindRef(ItemId));
	const EDabdabaCurrency From = bFromBank ? EDabdabaCurrency::Bank : EDabdabaCurrency::Cash;
	if (!VehicleId.IsEmpty())
	{
		int64 Total = 0;
		const EDabdabaPurchaseBlock Block = Economy->CheckPurchase(ShopId, ItemId, 1, From, Total);
		if (Block != EDabdabaPurchaseBlock::None)
		{
			SetStatus(DabdabaText::Reason(StaticEnum<EDabdabaPurchaseBlock>()->GetNameStringByValue(static_cast<int64>(Block))), true);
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
		CallRpc(TEXT("shop_buy"), Payload, [this](const FJsonObject&) { SetStatus(DabdabaText::Get(TEXT("Shop.Bought")), false); });
		return;
	}
	Economy->BuyItem(ShopId, ItemId, Quantity, From, FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		// garage_full and the other refusals each have their own sentence in the string table.
		SetStatus(Result.bOk ? DabdabaText::Get(TEXT("Shop.Bought")) : DabdabaText::Reason(Result.Reason), !Result.bOk);
		Redraw();
	}));
}

UWidget* UDabdabaShopScreen::BuildApp(const FDabdabaUI& UI)
{
	const UDabdabaContentSubsystem* Content = Sub<UDabdabaContentSubsystem>();
	const FDabdabaShopRow* Shop = Content && !Argument.IsEmpty() ? Content->FindRow<FDabdabaShopRow>(DabdabaEconomyTables::Shops, FName(*Argument)) : nullptr;
	if (!Shop)
	{
		return UI.Para(DabdabaText::Reason(TEXT("shop_not_found")));
	}
	const bool bVehicles = Shop->Type == TEXT("vehicles");
	const UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>();
	const FDabdabaWallet Wallet = Economy ? Economy->GetWallet() : FDabdabaWallet();
	TArray<FDabdabaItem> Rows = {
		UI.Heading(DabdabaText::RowName(FName(*Shop->Id), FText::FromString(Shop->DisplayName)), 28.f),
		UI.Choice(DabdabaText::Get(TEXT("Pay.From")), { DabdabaText::Format(TEXT("Shop.Cash"), DabdabaText::Rupees(Wallet.Cash)), DabdabaText::Format(TEXT("Shop.Bank"), DabdabaText::Rupees(Wallet.Bank)) }, bFromBank ? 1 : 0, [this](int32 Pick) { bFromBank = Pick == 1; Redraw(); }) };
	for (const FString& ItemText : Shop->Items)
	{
		const FName Id(*ItemText);
		const FDabdabaPriceRow* Price = PriceOf(Content, Id);
		double Unit = 0.0;
		// Fuel and repairs are sold at the pump and the garage, where the vehicle is.
		if (ItemText.StartsWith(TEXT("fuel_")) || ItemText.StartsWith(TEXT("svc_")) || !DabdabaEconomy::GetUnitPrice(Content, *Shop, Id, Unit))
		{
			continue;
		}
		const int32 Quantity = FMath::Max(1, Quantities.FindRef(Id));
		const bool bSingle = bVehicles || ItemText.StartsWith(TEXT("doc_")) || ItemText.StartsWith(TEXT("wpn_"));
		const int64 Total = DabdabaEconomy::ExpectedTotal(Unit, bSingle ? 1 : Quantity, Shop->PriceModifierPercent);
		const FText Name = ItemName(this, Content, Id);
		TArray<FDabdabaItem> Side;
		if (!bSingle)
		{
			Side.Add(UI.Button(INVTEXT("-"), [this, Id, Quantity]() { Quantities.Add(Id, FMath::Max(1, Quantity - 1)); Redraw(); }));
			Side.Add(FDabdabaItem(UI.Text(FText::AsNumber(Quantity), 15.f, EDabdabaUIColour::Paper, true), 0.f, HAlign_Center, VAlign_Center));
			Side.Add(UI.Button(INVTEXT("+"), [this, Id, Quantity]() { Quantities.Add(Id, FMath::Min(50, Quantity + 1)); Redraw(); }));
		}
		TArray<const FDabdabaOwnedVehicle*> For;
		for (const FDabdabaOwnedVehicle& Vehicle : Vehicles)
		{
			const FDabdabaVehicleRow* Row = FDabdabaVehicleStatics::FindVehicle(this, FName(*Vehicle.Row));
			if (Row && (Row->InsuranceItem == ItemText || Row->PucItem == ItemText))
			{
				For.Add(&Vehicle);
			}
		}
		const bool bNeedsVehicle = ItemText.StartsWith(TEXT("doc_insurance")) || ItemText.StartsWith(TEXT("doc_puc"));
		if (bNeedsVehicle)
		{
			for (const FDabdabaOwnedVehicle* Vehicle : For)
			{
				const FString VehicleId = Vehicle->Id;
				Side.Add(UI.Button(FText::FromString(Vehicle->Plate), [this, Id, VehicleId, Name, Total]()
				{
					Confirm(Name, DabdabaText::Format(TEXT("Shop.Question"), DabdabaText::Rupees(Total)), DabdabaText::Get(TEXT("Pay.Pay")), [this, Id, VehicleId]() { Buy(Id, VehicleId); });
				}, EDabdabaButtonStyle::Primary, 44.f, Pending == 0));
			}
			if (For.Num() == 0)
			{
				Side.Add(UI.Small(DabdabaText::Get(TEXT("Shop.NoVehicleForThis"))));
			}
		}
		else
		{
			Side.Add(UI.Button(DabdabaText::Get(TEXT("Shop.Buy")), [this, Id, Name, Total, bVehicles]()
			{
				if (bVehicles)
				{
					Confirm(Name, DabdabaText::Format(TEXT("Shop.Question"), DabdabaText::Rupees(Total)), DabdabaText::Get(TEXT("Pay.Pay")), [this, Id]() { Buy(Id, FString()); });
				}
				else
				{
					Buy(Id, FString());
				}
			}, EDabdabaButtonStyle::Primary));
		}
		TArray<FDabdabaItem> Lines = { UI.Text(Name, 15.f, EDabdabaUIColour::Paper, true), UI.Text(DabdabaText::Rupees(Total), 14.f, EDabdabaUIColour::Saffron, true) };
		if (Price && !EffectsText(*Price).IsEmpty())
		{
			Lines.Add(UI.Small(EffectsText(*Price)));
		}
		Rows.Add(UI.Box(UI.Row({ FDabdabaItem(UI.Column(Lines, 2.f), 1.f), FDabdabaItem(UI.Row(Side, 6.f), 0.f, HAlign_Right, VAlign_Center) })));
	}
	return MainScroll(UI, UI.Column(Rows));
}
