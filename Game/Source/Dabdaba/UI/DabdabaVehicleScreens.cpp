// See DabdabaVehicleScreens.h.

#include "UI/DabdabaVehicleScreens.h"

#include "Backend/DabdabaBackendJson.h"
#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/DabdabaPlayerController.h"
#include "UI/DabdabaUIManager.h"
#include "Vehicles/DabdabaRtoTest.h"
#include "Vehicles/DabdabaVehicleFuelComponent.h"
#include "Vehicles/DabdabaVehicleInteractionComponent.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "Vehicles/DabdabaVehicleServicePoints.h"
#include "Vehicles/DabdabaVehicleTypes.h"

namespace
{
	const FDabdabaPriceRow* PriceRowFor(const UDabdabaScreen& Screen, const FString& ItemId)
	{
		const UDabdabaContentSubsystem* Content = Screen.Sub<UDabdabaContentSubsystem>();
		return Content ? Content->FindRow<FDabdabaPriceRow>(DabdabaEconomyTables::Prices, FName(*ItemId)) : nullptr;
	}

	FText VehicleName(const UObject* Context, FName RowId)
	{
		const FDabdabaVehicleRow* Row = FDabdabaVehicleStatics::FindVehicle(Context, RowId);
		return Row ? DabdabaText::RowName(RowId, Row->DisplayName) : FText::FromName(RowId);
	}

	const TArray<EDabdabaLicenceClass>& TestedClasses()
	{
		static const TArray<EDabdabaLicenceClass> Classes = { EDabdabaLicenceClass::Mcwog, EDabdabaLicenceClass::Mcwg, EDabdabaLicenceClass::Auto, EDabdabaLicenceClass::Lmv };
		return Classes;
	}

	FText LicenceName(EDabdabaLicenceClass Class)
	{
		return DabdabaText::Get(TEXT("Licence.") + FDabdabaVehicleStatics::LicenceToId(Class).ToString());
	}
}

void UDabdabaPointScreen::SetPoint(AActor* InPoint)
{
	Point = InPoint;
	Redraw();
}

UDabdabaVehicleInteractionComponent* UDabdabaPointScreen::GetInteraction() const
{
	const APlayerController* Controller = GetOwningPlayer();
	return Controller ? Controller->FindComponentByClass<UDabdabaVehicleInteractionComponent>() : nullptr;
}

ADabdabaVehiclePawn* UDabdabaPointScreen::FindVehicle() const
{
	const UDabdabaVehicleInteractionComponent* Interaction = GetInteraction();
	if (ADabdabaVehiclePawn* Mine = Interaction ? Interaction->GetVehicle() : nullptr)
	{
		return Mine;
	}
	const AActor* Place = Point.Get();
	const UWorld* World = GetWorld();
	ADabdabaVehiclePawn* Best = nullptr;
	double BestDistance = ReachCm;
	if (Place && World)
	{
		// Own vehicles win over a stranger's parked closer to the pump.
		const FString Me = GetCharacterId();
		bool bBestIsMine = false;
		for (TActorIterator<ADabdabaVehiclePawn> It(World); It; ++It)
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

void UDabdabaPointScreen::Poll()
{
	const AActor* Place = Point.Get();
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	if (!Place || !Character || FVector::Dist(Character->GetActorLocation(), Place->GetActorLocation()) > ReachCm * 1.25)
	{
		Close();
		return;
	}
	ADabdabaVehiclePawn* Vehicle = FindVehicle();
	if (ShownVehicle.Get() != Vehicle)
	{
		ShownVehicle = Vehicle;
		Redraw();
	}
}

int32 UDabdabaFuelScreen::UnitsThatFit(double InTank, double TankUnits)
{
	return FMath::Max(0, FMath::FloorToInt32(TankUnits - InTank + UE_KINDA_SMALL_NUMBER));
}

UWidget* UDabdabaFuelScreen::BuildApp(const FDabdabaUI& UI)
{
	const ADabdabaVehiclePawn* Vehicle = FindVehicle();
	const UDabdabaVehicleFuelComponent* Fuel = Vehicle ? Vehicle->GetFuel() : nullptr;
	const ADabdabaFuelPump* Pump = Cast<ADabdabaFuelPump>(Point.Get());
	if (!Fuel || !Pump)
	{
		return UI.Para(DabdabaText::Get(TEXT("Fuel.NoVehicle")));
	}
	const FDabdabaPriceRow* Price = PriceRowFor(*this, Fuel->GetFuelItem());
	if (!Pump->Sells(Fuel->GetFuelItem()) || !Price)
	{
		return UI.Para(DabdabaText::Get(TEXT("Fuel.WrongFuel")));
	}
	const int32 Fits = UnitsThatFit(Fuel->GetUnits(), Fuel->GetTankUnits());
	if (Units <= 0 || Units > Fits)
	{
		Units = Fits;
	}
	auto Number = [](double Value) { return FText::FromString(FString::Printf(TEXT("%.1f"), Value)); };
	TArray<FDabdabaItem> Rows = {
		UI.Heading(VehicleName(this, Vehicle->GetVehicleRowId()), 26.f),
		UI.Bar(Fuel->GetTankUnits() > 0.f ? Fuel->GetUnits() / Fuel->GetTankUnits() : 0.f, EDabdabaUIColour::Saffron, 10.f),
		UI.Text(DabdabaText::Format(TEXT("Fuel.Tank"), Number(Fuel->GetUnits()), Number(Fuel->GetTankUnits()), DabdabaText::RowName(FName(*Price->Id), FText::FromString(Price->DisplayName)))) };
	if (Fits <= 0)
	{
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("Fuel.Full"))));
		return MainScroll(UI, UI.Column(Rows, 12.f));
	}
	Rows.Add(UI.Slider(DabdabaText::Format(TEXT("Fuel.Amount"), Units), Units, 1.f, Fits, [this](float Value)
	{
		Units = FMath::RoundToInt(Value);
		Redraw();
	}));
	Rows.Add(UI.Choice(DabdabaText::Get(TEXT("Pay.From")), { DabdabaText::Get(TEXT("Pay.Cash")), DabdabaText::Get(TEXT("Pay.Bank")) }, bFromBank ? 1 : 0, [this](int32 Pick)
	{
		bFromBank = Pick == 1;
		Redraw();
	}));
	// Nakama rounds the total the same way; the server's own price decides.
	const int64 Total = FMath::RoundToInt64(Price->PricePerUnit * Units);
	Rows.Add(UI.Button(DabdabaText::Format(TEXT("Fuel.Fill"), Units, DabdabaText::Rupees(Total)), [this]()
	{
		UDabdabaVehicleInteractionComponent* Interaction = GetInteraction();
		ADabdabaFuelPump* At = Cast<ADabdabaFuelPump>(Point.Get());
		if (Interaction && At)
		{
			Interaction->ServerRefuel(At, FindVehicle(), static_cast<float>(Units), bFromBank);
			Close();
		}
	}, EDabdabaButtonStyle::Primary));
	return MainScroll(UI, UI.Column(Rows, 12.f));
}

void FDabdabaOwnedVehicle::Parse(const FJsonObject& Payload, TArray<FDabdabaOwnedVehicle>& OutVehicles, int32& OutSlots)
{
	OutVehicles.Reset();
	OutSlots = static_cast<int32>(DabdabaBackendJson::GetInt64(Payload, TEXT("garage_slots")));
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
			FDabdabaOwnedVehicle Vehicle;
			Vehicle.Id = DabdabaBackendJson::GetString(**Item, TEXT("id"));
			Vehicle.Row = DabdabaBackendJson::GetString(**Item, TEXT("vehicle_row"));
			Vehicle.Plate = DabdabaBackendJson::GetString(**Item, TEXT("plate"));
			if (!Vehicle.Id.IsEmpty())
			{
				OutVehicles.Add(MoveTemp(Vehicle));
			}
		}
	}
}

void UDabdabaGarageScreen::OnShown()
{
	CallRpc(TEXT("inventory_list"), CharacterPayload(), [this](const FJsonObject& Payload)
	{
		FDabdabaOwnedVehicle::Parse(Payload, Vehicles, Slots);
		bLoaded = true;
		Redraw();
	});
}

UWidget* UDabdabaGarageScreen::BuildApp(const FDabdabaUI& UI)
{
	ADabdabaVehicleServicePoint* Garage = Cast<ADabdabaVehicleServicePoint>(Point.Get());
	if (!Garage)
	{
		return UI.Space(1.f);
	}
	TArray<FDabdabaItem> Left;
	const ADabdabaVehiclePawn* Here = FindVehicle();
	Left.Add(UI.Section(DabdabaText::Get(TEXT("Garage.Service"))));
	if (!Here)
	{
		Left.Add(UI.Para(DabdabaText::Get(TEXT("Garage.NoVehicle"))));
	}
	else
	{
		Left.Add(UI.Text(VehicleName(this, Here->GetVehicleRowId()), 16.f, EDabdabaUIColour::Paper, true));
		const FString Own = Here->GetRow() ? Here->GetRow()->ServiceItem : FString();
		for (const FString& ItemId : Garage->Items)
		{
			const FDabdabaPriceRow* Price = PriceRowFor(*this, ItemId);
			// A full service is priced by vehicle type, so only the right one is offered.
			if (!Price || (ItemId.StartsWith(TEXT("svc_vehicle_service_")) && ItemId != Own))
			{
				continue;
			}
			const FText Label = DabdabaText::Format(TEXT("Garage.Job"), DabdabaText::RowName(FName(*Price->Id), FText::FromString(Price->DisplayName)), DabdabaText::Rupees(Price->Price));
			Left.Add(UI.Button(Label, [this, ItemId, Label]()
			{
				Confirm(DabdabaText::Get(TEXT("Garage.Service")), Label, DabdabaText::Get(TEXT("Pay.Pay")), [this, ItemId]()
				{
					UDabdabaVehicleInteractionComponent* Interaction = GetInteraction();
					ADabdabaVehicleServicePoint* At = Cast<ADabdabaVehicleServicePoint>(Point.Get());
					if (Interaction && At)
					{
						Interaction->ServerService(At, FindVehicle(), ItemId, bFromBank);
						Close();
					}
				});
			}));
		}
		Left.Add(UI.Choice(DabdabaText::Get(TEXT("Pay.From")), { DabdabaText::Get(TEXT("Pay.Cash")), DabdabaText::Get(TEXT("Pay.Bank")) }, bFromBank ? 1 : 0, [this](int32 Pick)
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
	TArray<FDabdabaItem> Mine = { UI.Section(DabdabaText::Format(TEXT("Garage.Slots"), Vehicles.Num(), Slots)) };
	if (!bLoaded)
	{
		Mine[0] = UI.Section(DabdabaText::Get(TEXT("Common.Loading")));
	}
	else if (Vehicles.Num() == 0)
	{
		Mine.Add(UI.Para(DabdabaText::Get(TEXT("Garage.None"))));
	}
	else if (Vehicles.Num() >= Slots)
	{
		Mine.Add(UI.Small(DabdabaText::Get(TEXT("Garage.Full")), EDabdabaUIColour::Saffron));
	}
	for (const FDabdabaOwnedVehicle& Vehicle : Vehicles)
	{
		ADabdabaVehiclePawn* Out = GetWorld() ? ADabdabaVehiclePawn::FindOwned(GetWorld(), Vehicle.Id) : nullptr;
		const bool bHere = Out && FVector::Dist(Out->GetActorLocation(), Garage->GetActorLocation()) <= ReachCm;
		const FString Id = Vehicle.Id;
		UWidget* Button = UI.Button(DabdabaText::Get(bHere ? TEXT("Garage.Park") : Out ? TEXT("Garage.Tow") : TEXT("Garage.TakeOut")), [this, Id, bHere]()
		{
			UDabdabaVehicleInteractionComponent* Interaction = GetInteraction();
			ADabdabaVehicleServicePoint* At = Cast<ADabdabaVehicleServicePoint>(Point.Get());
			if (!Interaction || !At)
			{
				return;
			}
			if (bHere)
			{
				Interaction->ServerStoreVehicle(At, ADabdabaVehiclePawn::FindOwned(GetWorld(), Id));
			}
			else
			{
				Interaction->ServerTakeOutVehicle(At, Id);
			}
			Close();
		}, bHere ? EDabdabaButtonStyle::Outline : EDabdabaButtonStyle::Primary);
		Mine.Add(UI.Box(UI.Row({
			FDabdabaItem(UI.Column({ UI.Text(VehicleName(this, FName(*Vehicle.Row)), 15.f, EDabdabaUIColour::Paper, true), UI.Small(FText::FromString(Vehicle.Plate)) }, 2.f), 1.f),
			FDabdabaItem(Button, 0.f, HAlign_Right, VAlign_Center) })));
	}
	return MainScroll(UI, UI.Row({ FDabdabaItem(UI.Column(Mine), 1.2f), FDabdabaItem(LeftSide, 1.f) }, 18.f));
}

UWidget* UDabdabaRtoScreen::BuildApp(const FDabdabaUI& UI)
{
	auto Test = [this]() { const APlayerController* Controller = GetOwningPlayer(); return Controller ? Controller->FindComponentByClass<UDabdabaRtoTestComponent>() : nullptr; };
	TArray<FDabdabaItem> Rows = { UI.Para(DabdabaText::Get(TEXT("Rto.Steps"))), UI.Section(DabdabaText::Get(TEXT("Rto.Written"))) };
	for (const EDabdabaLicenceClass Class : TestedClasses())
	{
		Rows.Add(UI.Button(LicenceName(Class), [this, Test, Class]()
		{
			UDabdabaRtoTestComponent* Component = Test();
			ADabdabaRtoDesk* Desk = Cast<ADabdabaRtoDesk>(Point.Get());
			if (Component && Desk)
			{
				Component->ServerStartQuiz(Desk, Class);
				Close();
			}
		}));
	}
	Rows.Add(UI.Section(DabdabaText::Get(TEXT("Rto.Driving"))));
	Rows.Add(UI.Para(DabdabaText::Get(TEXT("Rto.DrivingHelp"))));
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Rto.Fees")), [this]()
	{
		// Fees and papers are items in the licence office's own shop.
		const UDabdabaContentSubsystem* Content = Sub<UDabdabaContentSubsystem>();
		const UDataTable* Shops = Content ? Content->GetTable(DabdabaEconomyTables::Shops) : nullptr;
		FName Office;
		if (Shops)
		{
			Shops->ForeachRow<FDabdabaShopRow>(TEXT("Rto"), [&Office](const FName& Id, const FDabdabaShopRow& Row)
			{
				if (Office.IsNone() && Row.Items.Contains(TEXT("doc_learner_licence")))
				{
					Office = Id;
				}
			});
		}
		UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>();
		if (Economy && !Office.IsNone())
		{
			Close();
			Economy->OnShopOpenRequested.Broadcast(Office);
		}
	}));
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("Rto.Collect")), [this, Test]()
	{
		UDabdabaRtoTestComponent* Component = Test();
		ADabdabaRtoDesk* Desk = Cast<ADabdabaRtoDesk>(Point.Get());
		if (Component && Desk)
		{
			Component->ServerCollectLicence(Desk);
			Close();
		}
	}, EDabdabaButtonStyle::Primary));
	return MainScroll(UI, UI.Column(Rows));
}

void UDabdabaPapersScreen::ShowPapers(const FDabdabaVehicleDocuments& InPapers, const FText& InDriver)
{
	Papers = InPapers;
	Driver = InDriver;
	Redraw();
}

UWidget* UDabdabaPapersScreen::BuildApp(const FDabdabaUI& UI)
{
	if (!Papers.bKnown)
	{
		return UI.Para(DabdabaText::Get(TEXT("Papers.Unknown")));
	}
	auto Line = [&UI](const TCHAR* Key, bool bGood)
	{
		return UI.Row({ FDabdabaItem(UI.Icon(bGood ? EDabdabaShape::Circle : EDabdabaShape::Triangle, bGood ? EDabdabaUIColour::Teal : EDabdabaUIColour::Siren, 14.f), 0.f, HAlign_Center, VAlign_Center),
			FDabdabaItem(UI.Text(DabdabaText::Get(Key)), 1.f), FDabdabaItem(UI.Text(DabdabaText::Get(bGood ? TEXT("Papers.Valid") : TEXT("Papers.Missing")), 14.f, bGood ? EDabdabaUIColour::Teal : EDabdabaUIColour::Siren, true)) });
	};
	TArray<FDabdabaItem> Rows = { UI.Heading(Driver, 26.f), UI.Text(FText::FromString(Papers.Plate), 16.f, EDabdabaUIColour::Paper, true), Line(TEXT("Papers.Registration"), Papers.bRegistered) };
	if (Papers.bInsuranceRequired)
	{
		Rows.Add(Line(TEXT("Papers.Insurance"), Papers.bInsuranceValid));
	}
	if (Papers.bPucRequired)
	{
		Rows.Add(Line(TEXT("Papers.Puc"), Papers.bPucValid));
	}
	Rows.Add(Line(TEXT("Papers.Licence"), Papers.FullLicences.Num() + Papers.LearnerLicences.Num() > 0 && !Papers.bLicenceSuspended));
	for (const EDabdabaLicenceClass Class : Papers.FullLicences)
	{
		Rows.Add(UI.Small(LicenceName(Class), EDabdabaUIColour::Paper));
	}
	for (const EDabdabaLicenceClass Class : Papers.LearnerLicences)
	{
		Rows.Add(UI.Small(DabdabaText::Format(TEXT("Papers.Learner"), LicenceName(Class)), EDabdabaUIColour::Paper));
	}
	Rows.Add(UI.Text(DabdabaText::Format(TEXT("Papers.Challans"), Papers.UnpaidChallans), 14.f, Papers.UnpaidChallans > 0 ? EDabdabaUIColour::Saffron : EDabdabaUIColour::Paper));
	return MainScroll(UI, UI.Column(Rows));
}
