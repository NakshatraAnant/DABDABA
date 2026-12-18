// Copyright [Working title]. All rights reserved.

#include "Jobs/BharatJobComponent.h"

#include "Character/BharatCharacter.h"
#include "Core/BharatComponentInjection.h"
#include "Engine/World.h"
#include "Jobs/BharatAutoDriverJob.h"
#include "Jobs/BharatJobBase.h"
#include "Jobs/BharatJobSubsystem.h"
#include "Jobs/BharatMechanicJob.h"
#include "Jobs/BharatVendorCart.h"
#include "Jobs/BharatVendorJob.h"
#include "Law/BharatArrestComponent.h"
#include "Law/BharatGameplayHelpers.h"
#include "Net/UnrealNetwork.h"
#include "Vehicles/BharatVehiclePawn.h"

#define LOCTEXT_NAMESPACE "BharatJobs"

BHARAT_INJECT_COMPONENT(ABharatCharacter, UBharatJobComponent, EBharatInjectWhere::Server);

UBharatJobComponent::UBharatJobComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

UBharatJobComponent* UBharatJobComponent::Get(const AActor* Character)
{
	return Character ? Character->FindComponentByClass<UBharatJobComponent>() : nullptr;
}

void UBharatJobComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBharatJobComponent, ActiveJob);
	DOREPLIFETIME_CONDITION(UBharatJobComponent, TaskState, COND_OwnerOnly);
}

void UBharatJobComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Job)
	{
		FinishJob(); // a disconnect still pays the salary of a full police shift
	}
	Super::EndPlay(EndPlayReason);
}

void UBharatJobComponent::BeginJob(FName JobId, TSubclassOf<UBharatJobBase> JobClass)
{
	ActiveJob = JobId;
	Job = NewObject<UBharatJobBase>(this, JobClass);
	Job->BeginShift();
	SampleAccumulator = 0.f;
	SetComponentTickEnabled(true);
	OnActiveJobChanged.Broadcast(ActiveJob);
}

void UBharatJobComponent::FinishJob()
{
	if (!Job)
	{
		return;
	}
	UBharatJobBase* Ending = Job;
	Ending->EndShift();
	Job = nullptr;
	ActiveJob = NAME_None;
	SetComponentTickEnabled(false);
	OnActiveJobChanged.Broadcast(ActiveJob);
}

void UBharatJobComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Job)
	{
		return;
	}
	SampleAccumulator += DeltaTime;
	if (SampleAccumulator < FBharatTuning::Get(this, TEXT("jobs.sample_interval_s")))
	{
		return;
	}
	const float Step = SampleAccumulator;
	SampleAccumulator = 0.f;
	const ABharatCharacter* Worker = Cast<ABharatCharacter>(GetOwner());
	const UBharatArrestComponent* Arrest = UBharatArrestComponent::Get(Worker);
	if ((Worker && Worker->IsDowned()) || (Arrest && Arrest->IsJailed()))
	{
		GetWorld()->GetSubsystem<UBharatJobSubsystem>()->EndShift(Cast<ABharatCharacter>(GetOwner()));
		return;
	}
	Job->TickJob(Step);
}

void UBharatJobComponent::OnRep_ActiveJob()
{
	OnActiveJobChanged.Broadcast(ActiveJob);
}

void UBharatJobComponent::OnRep_TaskState()
{
	OnTaskStateChanged.Broadcast(TaskState);
}

void UBharatJobComponent::ClientTaskPaid_Implementation(const FBharatJobPayment& Payment)
{
	OnTaskPaid.Broadcast(Payment);
}

bool UBharatJobComponent::ServerStartShift_Validate(FName) { return true; }
void UBharatJobComponent::ServerStartShift_Implementation(FName JobId)
{
	FText Reason;
	if (UBharatJobSubsystem* Jobs = GetWorld()->GetSubsystem<UBharatJobSubsystem>())
	{
		Jobs->StartShift(Cast<ABharatCharacter>(GetOwner()), JobId, Reason);
		BharatGameplay::Notify(GetOwner(), TEXT("Jobs"), LOCTEXT("ShiftTitle", "Work"), Reason);
	}
}

bool UBharatJobComponent::ServerEndShift_Validate() { return true; }
void UBharatJobComponent::ServerEndShift_Implementation()
{
	if (UBharatJobSubsystem* Jobs = GetWorld()->GetSubsystem<UBharatJobSubsystem>())
	{
		Jobs->EndShift(Cast<ABharatCharacter>(GetOwner()));
	}
}

bool UBharatJobComponent::ServerJobAction_Validate(const FBharatJobActionRequest& Request)
{
	return FMath::IsFinite(Request.Value);
}
void UBharatJobComponent::ServerJobAction_Implementation(const FBharatJobActionRequest& Request)
{
	if (Job)
	{
		Job->HandleAction(Request);
	}
}

bool UBharatJobComponent::ServerRequestRide_Validate(FVector Destination)
{
	return !Destination.ContainsNaN();
}
void UBharatJobComponent::ServerRequestRide_Implementation(FVector Destination)
{
	ABharatCharacter* Passenger = Cast<ABharatCharacter>(GetOwner());
	const ABharatVehiclePawn* Vehicle = Passenger ? Cast<ABharatVehiclePawn>(Passenger->GetCurrentVehicle()) : nullptr;
	const UBharatJobComponent* Driver = Vehicle && Vehicle->GetDriver() != Passenger ? Get(Vehicle->GetDriver()) : nullptr;
	UBharatAutoDriverJob* Fare = Driver ? Cast<UBharatAutoDriverJob>(Driver->GetJob()) : nullptr;
	if (!Fare || !Fare->OfferPlayerFare(Passenger, Destination))
	{
		BharatGameplay::Notify(Passenger, TEXT("Jobs"), LOCTEXT("RideTitle", "Auto"), LOCTEXT("RideRefused", "Sit in an auto whose driver is on duty and free."));
	}
}

bool UBharatJobComponent::ServerApproveRepair_Validate(APawn*, int32 Tip) { return Tip >= 0; }
void UBharatJobComponent::ServerApproveRepair_Implementation(APawn* Mechanic, int32 Tip)
{
	const UBharatJobComponent* Worker = Get(Mechanic);
	if (UBharatMechanicJob* Repair = Worker ? Cast<UBharatMechanicJob>(Worker->GetJob()) : nullptr)
	{
		Repair->ApproveByCustomer(Cast<ABharatCharacter>(GetOwner()), Tip);
	}
}

bool UBharatJobComponent::ServerBuyFromCart_Validate(ABharatVendorCart*, FName, int32 Quantity, int32 UnitPriceSeen)
{
	return Quantity > 0 && Quantity <= 100 && UnitPriceSeen >= 0;
}
void UBharatJobComponent::ServerBuyFromCart_Implementation(ABharatVendorCart* Cart, FName ItemId, int32 Quantity, int32 UnitPriceSeen)
{
	const UBharatJobComponent* Seller = IsValid(Cart) ? Get(Cart->GetVendor()) : nullptr;
	UBharatVendorJob* Vendor = Seller ? Cast<UBharatVendorJob>(Seller->GetJob()) : nullptr;
	if (!Vendor || !Vendor->SellToPlayer(Cast<ABharatCharacter>(GetOwner()), ItemId, Quantity, UnitPriceSeen))
	{
		BharatGameplay::Notify(GetOwner(), TEXT("Jobs"), LOCTEXT("CartTitle", "Cart"), LOCTEXT("CartRefused", "The sale did not go through. Check the price and stock."));
	}
}

#undef LOCTEXT_NAMESPACE
