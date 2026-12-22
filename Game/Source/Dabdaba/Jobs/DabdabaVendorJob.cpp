// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaVendorJob.h"

#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/World.h"
#include "Jobs/DabdabaJobComponent.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Jobs/DabdabaVendorCart.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Law/DabdabaLawSettings.h"

#define LOCTEXT_NAMESPACE "DabdabaVendor"

void UDabdabaVendorJob::BeginShift()
{
	Super::BeginShift();
	for (const FString& Item : Row().TaskSellable)
	{
		PricePercent.Add(FName(*Item), 100.0);
	}
	LoadStock();
}

void UDabdabaVendorJob::EndShift()
{
	if (Cart)
	{
		Cart->Destroy();
		Cart = nullptr;
	}
	Super::EndShift();
}

double UDabdabaVendorJob::StreetPrice(FName ItemId) const
{
	const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(this);
	const FDabdabaPriceRow* Price = Content ? Content->FindRow<FDabdabaPriceRow>(DabdabaEconomyTables::Prices, ItemId) : nullptr;
	return Price ? Price->Price : 0.0;
}

void UDabdabaVendorJob::LoadStock()
{
	const FString CharacterId = DabdabaGameplay::GetCharacterId(GetWorker());
	TWeakObjectPtr<UDabdabaVendorJob> WeakThis(this);
	DabdabaGameplay::CallServerRpc(this, TEXT("srv_inventory_list"), DabdabaGameplay::CharacterPayload(CharacterId), FDabdabaRpcComplete::CreateLambda([WeakThis](const FDabdabaRpcResult& Result)
	{
		UDabdabaVendorJob* Self = WeakThis.Get();
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if (!Self || !Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetArrayField(TEXT("items"), Items) || !Items)
		{
			return;
		}
		Self->Stock.Reset();
		for (const TSharedPtr<FJsonValue>& Value : *Items)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			FString Id;
			double Quantity = 0.0;
			if (Value.IsValid() && Value->TryGetObject(Item) && Item && (*Item)->TryGetStringField(TEXT("item_id"), Id) && (*Item)->TryGetNumberField(TEXT("quantity"), Quantity)
				&& Self->Row().TaskSellable.Contains(Id))
			{
				Self->Stock.Add(FName(*Id), FMath::FloorToInt32(Quantity));
			}
		}
		Self->PublishBoard();
	}));
}

void UDabdabaVendorJob::PublishBoard()
{
	if (!Cart)
	{
		return;
	}
	TArray<FDabdabaCartItem> Board;
	for (const TPair<FName, double>& Entry : PricePercent)
	{
		FDabdabaCartItem Item;
		Item.ItemId = Entry.Key;
		Item.UnitPrice = DabdabaJobs::UnitPrice(StreetPrice(Entry.Key), Entry.Value, Row());
		Item.Stock = Stock.FindRef(Entry.Key);
		Board.Add(Item);
	}
	Cart->SetBoard(Board);
}

void UDabdabaVendorJob::PlaceCart()
{
	ADabdabaCharacter* Worker = GetWorker();
	if (Cart || !Worker || Worker->GetCurrentVehicle())
	{
		return;
	}
	UWorld* World = GetWorld();
	const FVector Spot = Worker->GetActorLocation() + Worker->GetActorForwardVector() * 120.f;
	FHitResult Ground;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaVendorCart), false, Worker);
	if (!GetJobs()->IsCartSpotFree(Spot) || !World->LineTraceSingleByChannel(Ground, Spot + FVector(0, 0, 100), Spot - FVector(0, 0, 300), ECC_WorldStatic, Params) || Ground.ImpactNormal.Z < 0.9f)
	{
		Tell(LOCTEXT("BadSpot", "You need flat ground, away from other carts."));
		return;
	}
	const UDabdabaLawSettings* Settings = GetDefault<UDabdabaLawSettings>();
	UClass* CartClass = Settings->VendorCartClass.LoadSynchronous();
	if (!CartClass || !CartClass->IsChildOf<ADabdabaVendorCart>())
	{
		CartClass = ADabdabaVendorCart::StaticClass();
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Worker;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	Cart = World->SpawnActor<ADabdabaVendorCart>(CartClass, Ground.ImpactPoint, FRotator(0.f, Worker->GetActorRotation().Yaw, 0.f), SpawnParams);
	if (Cart)
	{
		PlayAnimation(TEXT("job_vendor_call_out"));
	}
	if (Cart)
	{
		Cart->SetVendor(Worker);
		PublishBoard();
		EditState().Stage = EDabdabaJobStage::Selling;
		EditState().Target = Cart->GetActorLocation();
		EditState().Instruction = LOCTEXT("Selling", "Serve your customers");
	}
}

bool UDabdabaVendorJob::IsAtCart() const
{
	return Cart && FVector::Dist(GetWorker()->GetActorLocation(), Cart->GetActorLocation()) <= FDabdabaTuning::Get(this, TEXT("jobs.vendor_customer_range_cm"));
}

double UDabdabaVendorJob::CustomersPerMinute(double BasePerMinute, double AveragePricePercent)
{
	// Linear demand: at the street price the base rate, twice that at half price, none at 150 percent.
	return BasePerMinute * FMath::Clamp((150.0 - AveragePricePercent) / 50.0, 0.0, 2.0);
}

void UDabdabaVendorJob::TickJob(float DeltaSeconds)
{
	if (!IsAtCart())
	{
		return; // nobody queues at an unattended cart
	}
	double Sum = 0.0;
	int32 InStock = 0;
	for (const TPair<FName, double>& Entry : PricePercent)
	{
		if (Stock.FindRef(Entry.Key) > 0)
		{
			Sum += Entry.Value;
			++InStock;
		}
	}
	const int32 QueueMax = FDabdabaTuning::GetInt(this, TEXT("jobs.vendor_queue_max"));
	if (InStock == 0 || EditState().QueueLength >= QueueMax)
	{
		return;
	}
	CustomerProgress += CustomersPerMinute(FDabdabaTuning::Get(this, TEXT("jobs.vendor_npc_customers_per_minute")), Sum / InStock) * DeltaSeconds / 60.0;
	while (CustomerProgress >= 1.0 && EditState().QueueLength < QueueMax)
	{
		CustomerProgress -= 1.0;
		++EditState().QueueLength;
	}
}

int32 UDabdabaVendorJob::SalesInLastMinute()
{
	const double Cutoff = NowS() - 60.0;
	SoldAt.RemoveAll([Cutoff](double Time) { return Time < Cutoff; });
	return SoldAt.Num();
}

void UDabdabaVendorJob::HandleAction(const FDabdabaJobActionRequest& Request)
{
	switch (Request.Action)
	{
	case EDabdabaJobAction::PlaceCart:
		PlaceCart();
		break;
	case EDabdabaJobAction::SetPrice:
		if (PricePercent.Contains(Request.Arg)
			&& dabdaba::rules::CheckSale(Request.Value, Row().TaskMinPricePercent, Row().TaskMaxMarkupPercent, 0, Row().TaskMaxSalesPerMinute) == dabdaba::rules::ETaskCheck::Ok)
		{
			PricePercent[Request.Arg] = Request.Value;
			PublishBoard();
		}
		else
		{
			Tell(LOCTEXT("BadPrice", "That price is outside what the ward office allows."));
		}
		break;
	case EDabdabaJobAction::ServeCustomer:
	{
		if (!IsAtCart() || EditState().QueueLength <= 0 || IsCoolingDown() || SalesInLastMinute() >= Row().TaskMaxSalesPerMinute)
		{
			return;
		}
		TArray<FName> Available;
		for (const TPair<FName, int32>& Entry : Stock)
		{
			if (Entry.Value > 0)
			{
				Available.Add(Entry.Key);
			}
		}
		if (Available.Num() == 0)
		{
			Tell(LOCTEXT("SoldOut", "Sold out. Buy more stock."));
			LoadStock(); // stock bought during the shift shows up here
			return;
		}
		--EditState().QueueLength;
		const FName Item = Available[FMath::RandHelper(Available.Num())];
		Sell(Item, 1, nullptr);
		PlayAnimation(Item.ToString().Contains(TEXT("chai")) ? FName(TEXT("job_vendor_chai_pour")) : FName(TEXT("job_vendor_wrap")));
		break;
	}
	case EDabdabaJobAction::AbandonTask:
		if (Cart)
		{
			Cart->Destroy();
			Cart = nullptr;
		}
		SetState(FDabdabaJobTaskState());
		break;
	default:
		Super::HandleAction(Request);
		break;
	}
}

bool UDabdabaVendorJob::SellToPlayer(ADabdabaCharacter* Buyer, FName ItemId, int32 Quantity, int32 UnitPriceSeen)
{
	if (!Buyer || Buyer == GetWorker() || !IsAtCart() || IsCoolingDown() || Quantity < 1 || Stock.FindRef(ItemId) < Quantity
		|| SalesInLastMinute() + Quantity > Row().TaskMaxSalesPerMinute
		|| FVector::Dist(Buyer->GetActorLocation(), Cart->GetActorLocation()) > FDabdabaTuning::Get(this, TEXT("jobs.vendor_customer_range_cm")))
	{
		return false;
	}
	const double* Percent = PricePercent.Find(ItemId);
	if (!Percent || DabdabaJobs::UnitPrice(StreetPrice(ItemId), *Percent, Row()) != UnitPriceSeen)
	{
		return false; // the vendor changed the price while the buyer was looking
	}
	Sell(ItemId, Quantity, Buyer);
	return true;
}

void UDabdabaVendorJob::Sell(FName ItemId, int32 Quantity, ADabdabaCharacter* Buyer)
{
	Stock.FindOrAdd(ItemId) -= Quantity;
	for (int32 Index = 0; Index < Quantity; ++Index)
	{
		SoldAt.Add(NowS());
	}
	const TSharedRef<FJsonObject> Facts = MakeShared<FJsonObject>();
	Facts->SetStringField(TEXT("item_id"), ItemId.ToString());
	Facts->SetNumberField(TEXT("quantity"), Quantity);
	Facts->SetNumberField(TEXT("unit_price"), DabdabaJobs::UnitPrice(StreetPrice(ItemId), PricePercent.FindRef(ItemId), Row()));
	Facts->SetStringField(TEXT("buyer"), Buyer ? TEXT("player") : TEXT("npc"));
	if (Buyer)
	{
		Facts->SetStringField(TEXT("buyer_character_id"), DabdabaGameplay::GetCharacterId(Buyer));
	}
	Report(Facts);
	PublishBoard();
}

void UDabdabaVendorJob::OnReported(const FDabdabaJobPayment& Payment)
{
	if (!Payment.bOk)
	{
		LoadStock();
	}
	Super::OnReported(Payment);
}

#undef LOCTEXT_NAMESPACE
