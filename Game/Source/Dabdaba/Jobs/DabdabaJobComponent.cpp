// Copyright DABDABA. All rights reserved.

#include "Jobs/DabdabaJobComponent.h"

#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaComponentInjection.h"
#include "Engine/World.h"
#include "Jobs/DabdabaAutoDriverJob.h"
#include "Jobs/DabdabaJobBase.h"
#include "Jobs/DabdabaJobSubsystem.h"
#include "Jobs/DabdabaMechanicJob.h"
#include "Jobs/DabdabaVendorCart.h"
#include "Jobs/DabdabaVendorJob.h"
#include "Law/DabdabaArrestComponent.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Net/UnrealNetwork.h"
#include "Vehicles/DabdabaVehiclePawn.h"

#define LOCTEXT_NAMESPACE "DabdabaJobs"

DABDABA_INJECT_COMPONENT(ADabdabaCharacter, UDabdabaJobComponent, EDabdabaInjectWhere::Server);

UDabdabaJobComponent::UDabdabaJobComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

UDabdabaJobComponent* UDabdabaJobComponent::Get(const AActor* Character)
{
	return Character ? Character->FindComponentByClass<UDabdabaJobComponent>() : nullptr;
}

void UDabdabaJobComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaJobComponent, ActiveJob);
	DOREPLIFETIME_CONDITION(UDabdabaJobComponent, TaskState, COND_OwnerOnly);
}

void UDabdabaJobComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Job)
	{
		FinishJob(); // a disconnect still pays the salary of a full police shift
	}
	Super::EndPlay(EndPlayReason);
}

void UDabdabaJobComponent::BeginJob(FName JobId, TSubclassOf<UDabdabaJobBase> JobClass)
{
	ActiveJob = JobId;
	Job = NewObject<UDabdabaJobBase>(this, JobClass);
	Job->BeginShift();
	SampleAccumulator = 0.f;
	SetComponentTickEnabled(true);
	OnActiveJobChanged.Broadcast(ActiveJob);
}

void UDabdabaJobComponent::FinishJob()
{
	if (!Job)
	{
		return;
	}
	UDabdabaJobBase* Ending = Job;
	Ending->EndShift();
	Job = nullptr;
	ActiveJob = NAME_None;
	SetComponentTickEnabled(false);
	OnActiveJobChanged.Broadcast(ActiveJob);
}

void UDabdabaJobComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Job)
	{
		return;
	}
	SampleAccumulator += DeltaTime;
	if (SampleAccumulator < FDabdabaTuning::Get(this, TEXT("jobs.sample_interval_s")))
	{
		return;
	}
	const float Step = SampleAccumulator;
	SampleAccumulator = 0.f;
	const ADabdabaCharacter* Worker = Cast<ADabdabaCharacter>(GetOwner());
	const UDabdabaArrestComponent* Arrest = UDabdabaArrestComponent::Get(Worker);
	if ((Worker && Worker->IsDowned()) || (Arrest && Arrest->IsJailed()))
	{
		GetWorld()->GetSubsystem<UDabdabaJobSubsystem>()->EndShift(Cast<ADabdabaCharacter>(GetOwner()));
		return;
	}
	Job->TickJob(Step);
}

void UDabdabaJobComponent::OnRep_ActiveJob()
{
	OnActiveJobChanged.Broadcast(ActiveJob);
}

void UDabdabaJobComponent::OnRep_TaskState()
{
	OnTaskStateChanged.Broadcast(TaskState);
}

void UDabdabaJobComponent::ClientTaskPaid_Implementation(const FDabdabaJobPayment& Payment)
{
	OnTaskPaid.Broadcast(Payment);
}

bool UDabdabaJobComponent::ServerStartShift_Validate(FName) { return true; }
void UDabdabaJobComponent::ServerStartShift_Implementation(FName JobId)
{
	FText Reason;
	if (UDabdabaJobSubsystem* Jobs = GetWorld()->GetSubsystem<UDabdabaJobSubsystem>())
	{
		Jobs->StartShift(Cast<ADabdabaCharacter>(GetOwner()), JobId, Reason);
		DabdabaGameplay::Notify(GetOwner(), TEXT("Jobs"), LOCTEXT("ShiftTitle", "Work"), Reason);
	}
}

bool UDabdabaJobComponent::ServerEndShift_Validate() { return true; }
void UDabdabaJobComponent::ServerEndShift_Implementation()
{
	if (UDabdabaJobSubsystem* Jobs = GetWorld()->GetSubsystem<UDabdabaJobSubsystem>())
	{
		Jobs->EndShift(Cast<ADabdabaCharacter>(GetOwner()));
	}
}

bool UDabdabaJobComponent::ServerJobAction_Validate(const FDabdabaJobActionRequest& Request)
{
	return FMath::IsFinite(Request.Value);
}
void UDabdabaJobComponent::ServerJobAction_Implementation(const FDabdabaJobActionRequest& Request)
{
	if (Job)
	{
		Job->HandleAction(Request);
	}
}

bool UDabdabaJobComponent::ServerRequestRide_Validate(FVector Destination)
{
	return !Destination.ContainsNaN();
}
void UDabdabaJobComponent::ServerRequestRide_Implementation(FVector Destination)
{
	ADabdabaCharacter* Passenger = Cast<ADabdabaCharacter>(GetOwner());
	const ADabdabaVehiclePawn* Vehicle = Passenger ? Cast<ADabdabaVehiclePawn>(Passenger->GetCurrentVehicle()) : nullptr;
	const UDabdabaJobComponent* Driver = Vehicle && Vehicle->GetDriver() != Passenger ? Get(Vehicle->GetDriver()) : nullptr;
	UDabdabaAutoDriverJob* Fare = Driver ? Cast<UDabdabaAutoDriverJob>(Driver->GetJob()) : nullptr;
	if (!Fare || !Fare->OfferPlayerFare(Passenger, Destination))
	{
		DabdabaGameplay::Notify(Passenger, TEXT("Jobs"), LOCTEXT("RideTitle", "Auto"), LOCTEXT("RideRefused", "Sit in an auto whose driver is on duty and free."));
	}
}

bool UDabdabaJobComponent::ServerApproveRepair_Validate(APawn*, int32 Tip) { return Tip >= 0; }
void UDabdabaJobComponent::ServerApproveRepair_Implementation(APawn* Mechanic, int32 Tip)
{
	const UDabdabaJobComponent* Worker = Get(Mechanic);
	if (UDabdabaMechanicJob* Repair = Worker ? Cast<UDabdabaMechanicJob>(Worker->GetJob()) : nullptr)
	{
		Repair->ApproveByCustomer(Cast<ADabdabaCharacter>(GetOwner()), Tip);
	}
}

bool UDabdabaJobComponent::ServerBuyFromCart_Validate(ADabdabaVendorCart*, FName, int32 Quantity, int32 UnitPriceSeen)
{
	return Quantity > 0 && Quantity <= 100 && UnitPriceSeen >= 0;
}
void UDabdabaJobComponent::ServerBuyFromCart_Implementation(ADabdabaVendorCart* Cart, FName ItemId, int32 Quantity, int32 UnitPriceSeen)
{
	const UDabdabaJobComponent* Seller = IsValid(Cart) ? Get(Cart->GetVendor()) : nullptr;
	UDabdabaVendorJob* Vendor = Seller ? Cast<UDabdabaVendorJob>(Seller->GetJob()) : nullptr;
	if (!Vendor || !Vendor->SellToPlayer(Cast<ADabdabaCharacter>(GetOwner()), ItemId, Quantity, UnitPriceSeen))
	{
		DabdabaGameplay::Notify(GetOwner(), TEXT("Jobs"), LOCTEXT("CartTitle", "Cart"), LOCTEXT("CartRefused", "The sale did not go through. Check the price and stock."));
	}
}

#undef LOCTEXT_NAMESPACE
