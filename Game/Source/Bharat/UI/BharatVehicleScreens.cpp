// See BharatVehicleScreens.h.

#include "UI/BharatVehicleScreens.h"

#include "Backend/BharatBackendJson.h"
#include "Character/BharatCharacter.h"
#include "Core/BharatContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Economy/BharatEconomySubsystem.h"
#include "Economy/BharatEconomyTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/BharatPlayerController.h"
#include "UI/BharatUIManager.h"
#include "Vehicles/BharatRtoTest.h"
#include "Vehicles/BharatVehicleFuelComponent.h"
#include "Vehicles/BharatVehicleInteractionComponent.h"
#include "Vehicles/BharatVehiclePawn.h"
#include "Vehicles/BharatVehicleServicePoints.h"
#include "Vehicles/BharatVehicleTypes.h"

namespace
{
	const FBharatPriceRow* PriceRowFor(const UBharatScreen& Screen, const FString& ItemId)
	{
		const UBharatContentSubsystem* Content = Screen.Sub<UBharatContentSubsystem>();
		return Content ? Content->FindRow<FBharatPriceRow>(BharatEconomyTables::Prices, FName(*ItemId)) : nullptr;
	}

	FText VehicleName(const UObject* Context, FName RowId)
	{
		const FBharatVehicleRow* Row = FBharatVehicleStatics::FindVehicle(Context, RowId);
		return Row ? Row->DisplayName : FText::FromName(RowId);
	}

	const TArray<EBharatLicenceClass>& TestedClasses()
	{
		static const TArray<EBharatLicenceClass> Classes = { EBharatLicenceClass::Mcwog, EBharatLicenceClass::Mcwg, EBharatLicenceClass::Auto, EBharatLicenceClass::Lmv };
		return Classes;
	}

	FText LicenceName(EBharatLicenceClass Class)
	{
		return BharatText::Get(TEXT("Licence.") + FBharatVehicleStatics::LicenceToId(Class).ToString());
	}
}

void UBharatPointScreen::SetPoint(AActor* InPoint)
{
	Point = InPoint;
	Redraw();
}

UBharatVehicleInteractionComponent* UBharatPointScreen::GetInteraction() const
{
	const APlayerController* Controller = GetOwningPlayer();
	return Controller ? Controller->FindComponentByClass<UBharatVehicleInteractionComponent>() : nullptr;
}

ABharatVehiclePawn* UBharatPointScreen::FindVehicle() const
{
	const UBharatVehicleInteractionComponent* Interaction = GetInteraction();
	if (ABharatVehiclePawn* Mine = Interaction ? Interaction->GetVehicle() : nullptr)
	{
		return Mine;
	}
	const AActor* Place = Point.Get();
	const UWorld* World = GetWorld();
	ABharatVehiclePawn* Best = nullptr;
	double BestDistance = ReachCm;
	if (Place && World)
	{
		// Own vehicles win over a stranger's parked closer to the pump.
		const FString Me = GetCharacterId();
		bool bBestIsMine = false;
		for (TActorIterator<ABharatVehiclePawn> It(World); It; ++It)
		{
			const double Distance = FVector::Dist(It->GetActorLocation(), Place->GetActorLocation());
			const bool bMine = !Me.IsEmpty() && It->GetOwnerCharacterId() == Me;
			if (Distance <= ReachCm && (bMine == bBestIsMine ? Distance <= BestDistance : bMine))
			{
				Best = *It;
				BestDistance = Distance;
				bBestIsMine = bMine;
			}
		}
	}
	return Best;
}

void UBharatPointScreen::Poll()
{
	const AActor* Place = Point.Get();
	const ABharatCharacter* Character = GetBharatCharacter();
	if (!Place || !Character || FVector::Dist(Character->GetActorLocation(), Place->GetActorLocation()) > ReachCm * 1.25)
	{
		Close();
		return;
	}
	ABharatVehiclePawn* Vehicle = FindVehicle();
	if (ShownVehicle.Get() != Vehicle)
	{
		ShownVehicle = Vehicle;
		Redraw();
	}
}

int32 UBharatFuelScreen::UnitsThatFit(double InTank, double TankUnits)
{
	return FMath::Max(0, FMath::FloorToInt32(TankUnits - InTank + UE_KINDA_SMALL_NUMBER));
}

UWidget* UBharatFuelScreen::BuildApp(const FBharatUI& UI)
{
	const ABharatVehiclePawn* Vehicle = FindVehicle();
	const UBharatVehicleFuelComponent* Fuel = Vehicle ? Vehicle->GetFuel() : nullptr;
	const ABharatFuelPump* Pump = Cast<ABharatFuelPump>(Point.Get());
	if (!Fuel || !Pump)
	{
		return UI.Para(BharatText::Get(TEXT("Fuel.NoVehicle")));
	}
	const FBharatPriceRow* Price = PriceRowFor(*this, Fuel->GetFuelItem());
	if (!Pump->Sells(Fuel->GetFuelItem()) || !Price)
	{
		return UI.Para(BharatText::Get(TEXT("Fuel.WrongFuel")));
	}
	const int32 Fits = UnitsThatFit(Fuel->GetUnits(), Fuel->GetTankUnits());
	if (Units <= 0 || Units > Fits)
	{
		Units = Fits;
	}
	auto Number = [](double Value) { return FText::FromString(FString::Printf(TEXT("%.1f"), Value)); };
	TArray<FBharatItem> Rows = {
		UI.Heading(VehicleName(this, Vehicle->GetVehicleRowId()), 26.f),
		UI.Bar(Fuel->GetTankUnits() > 0.f ? Fuel->GetUnits() / Fuel->GetTankUnits() : 0.f, EBharatUIColour::Saffron, 10.f),
		UI.Text(BharatText::Format(TEXT("Fuel.Tank"), Number(Fuel->GetUnits()), Number(Fuel->GetTankUnits()), FText::FromString(Price->DisplayName))) };
	if (Fits <= 0)
	{
		Rows.Add(UI.Para(BharatText::Get(TEXT("Fuel.Full"))));
		return MainScroll(UI, UI.Column(Rows, 12.f));
	}
	Rows.Add(UI.Slider(BharatText::Format(TEXT("Fuel.Amount"), Units), Units, 1.f, Fits, [this](float Value)
	{
		Units = FMath::RoundToInt(Value);
		Redraw();
	}));
	Rows.Add(UI.Choice(BharatText::Get(TEXT("Pay.From")), { BharatText::Get(TEXT("Pay.Cash")), BharatText::Get(TEXT("Pay.Bank")) }, bFromBank ? 1 : 0, [this](int32 Pick)
	{
		bFromBank = Pick == 1;
		Redraw();
	}));
	// Nakama rounds the total the same way; the server's own price decides.
	const int64 Total = FMath::RoundToInt64(Price->PricePerUnit * Units);
	Rows.Add(UI.Button(BharatText::Format(TEXT("Fuel.Fill"), Units, BharatText::Rupees(Total)), [this]()
	{
		UBharatVehicleInteractionComponent* Interaction = GetInteraction();
		ABharatFuelPump* At = Cast<ABharatFuelPump>(Point.Get());
		if (Interaction && At)
		{
			Interaction->ServerRefuel(At, FindVehicle(), static_cast<float>(Units), bFromBank);
			Close();
		}
	}, EBharatButtonStyle::Primary));
	return MainScroll(UI, UI.Column(Rows, 12.f));
}

void FBharatOwnedVehicle::Parse(const FJsonObject& Payload, TArray<FBharatOwnedVehicle>& OutVehicles, int32& OutSlots)
{
	OutVehicles.Reset();
	OutSlots = static_cast<int32>(BharatBackendJson::GetInt64(Payload, TEXT("garage_slots")));
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!Payload.TryGetArrayField(TEXT("vehicles"), List))
	{
		return;
	}
	for (const TSharedPtr<FJsonValue>& Value : *List)
	{
		const TSharedPtr<FJsonObject>* Item = nullptr;
		if (Value.IsValid() && Value->TryGetObject(Item) && Item)
		{
			FBharatOwnedVehicle Vehicle;
			Vehicle.Id = BharatBackendJson::GetString(**Item, TEXT("id"));
			Vehicle.Row = BharatBackendJson::GetString(**Item, TEXT("vehicle_row"));
			Vehicle.Plate = BharatBackendJson::GetString(**Item, TEXT("plate"));
			if (!Vehicle.Id.IsEmpty())
			{
				OutVehicles.Add(MoveTemp(Vehicle));
			}
		}
	}
}

void UBharatGarageScreen::OnShown()
{
	CallRpc(TEXT("inventory_list"), CharacterPayload(), [this](const FJsonObject& Payload)
	{
		FBharatOwnedVehicle::Parse(Payload, Vehicles, Slots);
		bLoaded = true;
		Redraw();
	});
}

UWidget* UBharatGarageScreen::BuildApp(const FBharatUI& UI)
{
	ABharatVehicleServicePoint* Garage = Cast<ABharatVehicleServicePoint>(Point.Get());
	if (!Garage)
	{
		return UI.Space(1.f);
	}
	TArray<FBharatItem> Left;
	const ABharatVehiclePawn* Here = FindVehicle();
	Left.Add(UI.Section(BharatText::Get(TEXT("Garage.Service"))));
	if (!Here)
	{
		Left.Add(UI.Para(BharatText::Get(TEXT("Garage.NoVehicle"))));
	}
	else
	{
		Left.Add(UI.Text(VehicleName(this, Here->GetVehicleRowId()), 16.f, EBharatUIColour::Paper, true));
		const FString Own = Here->GetRow() ? Here->GetRow()->ServiceItem : FString();
		for (const FString& ItemId : Garage->Items)
		{
			const FBharatPriceRow* Price = PriceRowFor(*this, ItemId);
			// A full service is priced by vehicle type, so only the right one is offered.
			if (!Price || (ItemId.StartsWith(TEXT("svc_vehicle_service_")) && ItemId != Own))
			{
				continue;
			}
			const FText Label = BharatText::Format(TEXT("Garage.Job"), FText::FromString(Price->DisplayName), BharatText::Rupees(Price->Price));
			Left.Add(UI.Button(Label, [this, ItemId, Label]()
			{
				Confirm(BharatText::Get(TEXT("Garage.Service")), Label, BharatText::Get(TEXT("Pay.Pay")), [this, ItemId]()
				{
					UBharatVehicleInteractionComponent* Interaction = GetInteraction();
					ABharatVehicleServicePoint* At = Cast<ABharatVehicleServicePoint>(Point.Get());
					if (Interaction && At)
					{
						Interaction->ServerService(At, FindVehicle(), ItemId, bFromBank);
						Close();
					}
				});
			}));
		}
		Left.Add(UI.Choice(BharatText::Get(TEXT("Pay.From")), { BharatText::Get(TEXT("Pay.Cash")), BharatText::Get(TEXT("Pay.Bank")) }, bFromBank ? 1 : 0, [this](int32 Pick)
		{
			bFromBank = Pick == 1;
			Redraw();
		}));
	}
	UWidget* LeftSide = UI.Column(Left);
	if (!Garage->bStoresVehicles)
	{
		return MainScroll(UI, LeftSide);
	}
	TArray<FBharatItem> Mine = { UI.Section(BharatText::Format(TEXT("Garage.Slots"), Vehicles.Num(), Slots)) };
	if (!bLoaded)
	{
		Mine[0] = UI.Section(BharatText::Get(TEXT("Common.Loading")));
	}
	else if (Vehicles.Num() == 0)
	{
		Mine.Add(UI.Para(BharatText::Get(TEXT("Garage.None"))));
	}
	else if (Vehicles.Num() >= Slots)
	{
		Mine.Add(UI.Small(BharatText::Get(TEXT("Garage.Full")), EBharatUIColour::Saffron));
	}
	for (const FBharatOwnedVehicle& Vehicle : Vehicles)
	{
		ABharatVehiclePawn* Out = GetWorld() ? ABharatVehiclePawn::FindOwned(GetWorld(), Vehicle.Id) : nullptr;
		const bool bHere = Out && FVector::Dist(Out->GetActorLocation(), Garage->GetActorLocation()) <= ReachCm;
		const FString Id = Vehicle.Id;
		UWidget* Button = UI.Button(BharatText::Get(bHere ? TEXT("Garage.Park") : Out ? TEXT("Garage.Tow") : TEXT("Garage.TakeOut")), [this, Id, bHere]()
		{
			UBharatVehicleInteractionComponent* Interaction = GetInteraction();
			ABharatVehicleServicePoint* At = Cast<ABharatVehicleServicePoint>(Point.Get());
			if (!Interaction || !At)
			{
				return;
			}
			if (bHere)
			{
				Interaction->ServerStoreVehicle(At, ABharatVehiclePawn::FindOwned(GetWorld(), Id));
			}
			else
			{
				Interaction->ServerTakeOutVehicle(At, Id);
			}
			Close();
		}, bHere ? EBharatButtonStyle::Outline : EBharatButtonStyle::Primary);
		Mine.Add(UI.Box(UI.Row({
			FBharatItem(UI.Column({ UI.Text(VehicleName(this, FName(*Vehicle.Row)), 15.f, EBharatUIColour::Paper, true), UI.Small(FText::FromString(Vehicle.Plate)) }, 2.f), 1.f),
			FBharatItem(Button, 0.f, HAlign_Right, VAlign_Center) })));
	}
	return MainScroll(UI, UI.Row({ FBharatItem(UI.Column(Mine), 1.2f), FBharatItem(LeftSide, 1.f) }, 18.f));
}

UWidget* UBharatRtoScreen::BuildApp(const FBharatUI& UI)
{
	auto Test = [this]() { const APlayerController* Controller = GetOwningPlayer(); return Controller ? Controller->FindComponentByClass<UBharatRtoTestComponent>() : nullptr; };
	TArray<FBharatItem> Rows = { UI.Para(BharatText::Get(TEXT("Rto.Steps"))), UI.Section(BharatText::Get(TEXT("Rto.Written"))) };
	for (const EBharatLicenceClass Class : TestedClasses())
	{
		Rows.Add(UI.Button(LicenceName(Class), [this, Test, Class]()
		{
			UBharatRtoTestComponent* Component = Test();
			ABharatRtoDesk* Desk = Cast<ABharatRtoDesk>(Point.Get());
			if (Component && Desk)
			{
				Component->ServerStartQuiz(Desk, Class);
				Close();
			}
		}));
	}
	Rows.Add(UI.Section(BharatText::Get(TEXT("Rto.Driving"))));
	Rows.Add(UI.Para(BharatText::Get(TEXT("Rto.DrivingHelp"))));
	Rows.Add(UI.Button(BharatText::Get(TEXT("Rto.Fees")), [this]()
	{
		// Fees and papers are items in the licence office's own shop.
		const UBharatContentSubsystem* Content = Sub<UBharatContentSubsystem>();
		const UDataTable* Shops = Content ? Content->GetTable(BharatEconomyTables::Shops) : nullptr;
		FName Office;
		if (Shops)
		{
			Shops->ForeachRow<FBharatShopRow>(TEXT("Rto"), [&Office](const FName& Id, const FBharatShopRow& Row)
			{
				if (Office.IsNone() && Row.Items.Contains(TEXT("doc_learner_licence")))
				{
					Office = Id;
				}
			});
		}
		UBharatEconomySubsystem* Economy = Sub<UBharatEconomySubsystem>();
		if (Economy && !Office.IsNone())
		{
			Close();
			Economy->OnShopOpenRequested.Broadcast(Office);
		}
	}));
	Rows.Add(UI.Button(BharatText::Get(TEXT("Rto.Collect")), [this, Test]()
	{
		UBharatRtoTestComponent* Component = Test();
		ABharatRtoDesk* Desk = Cast<ABharatRtoDesk>(Point.Get());
		if (Component && Desk)
		{
			Component->ServerCollectLicence(Desk);
			Close();
		}
	}, EBharatButtonStyle::Primary));
	return MainScroll(UI, UI.Column(Rows));
}

void UBharatPapersScreen::ShowPapers(const FBharatVehicleDocuments& InPapers, const FText& InDriver)
{
	Papers = InPapers;
	Driver = InDriver;
	Redraw();
}

UWidget* UBharatPapersScreen::BuildApp(const FBharatUI& UI)
{
	if (!Papers.bKnown)
	{
		return UI.Para(BharatText::Get(TEXT("Papers.Unknown")));
	}
	auto Line = [&UI](const TCHAR* Key, bool bGood)
	{
		return UI.Row({ FBharatItem(UI.Icon(bGood ? EBharatShape::Circle : EBharatShape::Triangle, bGood ? EBharatUIColour::Teal : EBharatUIColour::Siren, 14.f), 0.f, HAlign_Center, VAlign_Center),
			FBharatItem(UI.Text(BharatText::Get(Key)), 1.f), FBharatItem(UI.Text(BharatText::Get(bGood ? TEXT("Papers.Valid") : TEXT("Papers.Missing")), 14.f, bGood ? EBharatUIColour::Teal : EBharatUIColour::Siren, true)) });
	};
	TArray<FBharatItem> Rows = { UI.Heading(Driver, 26.f), UI.Text(FText::FromString(Papers.Plate), 16.f, EBharatUIColour::Paper, true), Line(TEXT("Papers.Registration"), Papers.bRegistered) };
	if (Papers.bInsuranceRequired)
	{
		Rows.Add(Line(TEXT("Papers.Insurance"), Papers.bInsuranceValid));
	}
	if (Papers.bPucRequired)
	{
		Rows.Add(Line(TEXT("Papers.Puc"), Papers.bPucValid));
	}
	Rows.Add(Line(TEXT("Papers.Licence"), Papers.FullLicences.Num() + Papers.LearnerLicences.Num() > 0 && !Papers.bLicenceSuspended));
	for (const EBharatLicenceClass Class : Papers.FullLicences)
	{
		Rows.Add(UI.Small(LicenceName(Class), EBharatUIColour::Paper));
	}
	for (const EBharatLicenceClass Class : Papers.LearnerLicences)
	{
		Rows.Add(UI.Small(BharatText::Format(TEXT("Papers.Learner"), LicenceName(Class)), EBharatUIColour::Paper));
	}
	Rows.Add(UI.Text(BharatText::Format(TEXT("Papers.Challans"), Papers.UnpaidChallans), 14.f, Papers.UnpaidChallans > 0 ? EBharatUIColour::Saffron : EBharatUIColour::Paper));
	return MainScroll(UI, UI.Column(Rows));
}
