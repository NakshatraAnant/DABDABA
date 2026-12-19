// Copyright DABDABA. All rights reserved.

#include "Look/DabdabaVehicleLook.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Look/DabdabaLookSubsystem.h"
#include "Misc/Crc.h"
#include "Misc/PackageName.h"
#include "Vehicles/DabdabaVehicleDamageComponent.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "World/DabdabaWeatherSubsystem.h"

namespace DabdabaVehicleLookPrivate
{
	TArray<const FDabdabaLookVehicleDressRow*> Rows(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
		const UDabdabaContentSubsystem* Content = Game ? Game->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
		return Content ? Content->GetAllRows<FDabdabaLookVehicleDressRow>(DabdabaLookTables::VehicleDress) : TArray<const FDabdabaLookVehicleDressRow*>();
	}
}

UDabdabaVehicleLookComponent::UDabdabaVehicleLookComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = 2.f;
}

void UDabdabaVehicleLookComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}
	Refresh();
}

void UDabdabaVehicleLookComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Refresh();
}

const FDabdabaLookVehicleDressRow* UDabdabaVehicleLookComponent::FindDress(const UObject* WorldContext, FName VehicleRow)
{
	for (const FDabdabaLookVehicleDressRow* Row : DabdabaVehicleLookPrivate::Rows(WorldContext))
	{
		if (Row->Vehicles.Contains(VehicleRow.ToString()))
		{
			return Row;
		}
	}
	return nullptr;
}

int32 UDabdabaVehicleLookComponent::StickerNumber(const UObject* WorldContext, const FString& Sticker)
{
	TArray<FString> Atlas;
	for (const FDabdabaLookVehicleDressRow* Row : DabdabaVehicleLookPrivate::Rows(WorldContext))
	{
		for (const FString& Name : Row->Stickers)
		{
			Atlas.AddUnique(Name);
		}
	}
	return Atlas.IndexOfByKey(Sticker) + 1;
}

dabdaba::rules::FVehicleWear UDabdabaVehicleLookComponent::WearFor(const UObject* WorldContext, FName VehicleRow, uint64 InSeed, float Damage)
{
	const FDabdabaLookVehicleDressRow* Dress = FindDress(WorldContext, VehicleRow);
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UDabdabaWeatherSubsystem* Weather = World ? World->GetSubsystem<UDabdabaWeatherSubsystem>() : nullptr;
	return dabdaba::rules::VehicleWear(InSeed, Damage, Weather ? Weather->GetWetness() : 0.0, Weather ? Weather->GetHaze() : 0.0,
		Dress ? Dress->Stickers.Num() : 0, Dress ? Dress->Accessories.Num() : 0);
}

void UDabdabaVehicleLookComponent::ApplyWear(UPrimitiveComponent& Body, const UObject* WorldContext, FName VehicleRow, const dabdaba::rules::FVehicleWear& Wear)
{
	const FDabdabaLookVehicleDressRow* Dress = FindDress(WorldContext, VehicleRow);
	const bool bSticker = Dress && Dress->Stickers.IsValidIndex(Wear.Sticker);
	Body.SetCustomPrimitiveDataFloat(0, static_cast<float>(Wear.Dirt));
	Body.SetCustomPrimitiveDataFloat(1, static_cast<float>(Wear.Mud));
	Body.SetCustomPrimitiveDataFloat(2, static_cast<float>(Wear.Dents));
	Body.SetCustomPrimitiveDataFloat(3, static_cast<float>(Wear.Fade));
	Body.SetCustomPrimitiveDataFloat(4, bSticker ? static_cast<float>(StickerNumber(WorldContext, Dress->Stickers[Wear.Sticker])) : 0.f);
}

void UDabdabaVehicleLookComponent::Refresh()
{
	ADabdabaVehiclePawn* Vehicle = Cast<ADabdabaVehiclePawn>(GetOwner());
	if (!Vehicle || Vehicle->GetVehicleRowId().IsNone())
	{
		return; // Not replicated yet.
	}
	if (Seed == 0)
	{
		// An owned vehicle keeps its look for life. The others take it from where they were first seen.
		const FString Key = Vehicle->GetOwnedVehicleId().IsEmpty() ? Vehicle->GetVehicleRowId().ToString() + Vehicle->GetActorLocation().GridSnap(1000.0).ToCompactString() : Vehicle->GetOwnedVehicleId();
		Seed = (static_cast<uint64>(FCrc::StrCrc32(*Key)) << 1) | 1ull;
	}
	float Damage = 0.f;
	if (const UDabdabaVehicleDamageComponent* State = Vehicle->FindComponentByClass<UDabdabaVehicleDamageComponent>())
	{
		// Panels run from 1 (whole) to 0.
		for (const float Panel : State->GetCondition().Panels)
		{
			Damage += (1.f - Panel) / State->GetCondition().Panels.Num();
		}
	}
	const dabdaba::rules::FVehicleWear Wear = WearFor(this, Vehicle->GetVehicleRowId(), Seed, Damage);
	ApplyWear(*Vehicle->GetMesh(), this, Vehicle->GetVehicleRowId(), Wear);
	const UDabdabaLookSubsystem* Look = UDabdabaLookSubsystem::Get(this);
	HangAccessories(Look && Look->Feature(TEXT("vehicle_accessories")) > 0.f ? Wear.Accessories : 0);
}

void UDabdabaVehicleLookComponent::HangAccessories(uint32 Wanted)
{
	if (Wanted == Hung)
	{
		return;
	}
	Hung = Wanted;
	for (UStaticMeshComponent* Old : Accessories)
	{
		if (Old)
		{
			Old->DestroyComponent();
		}
	}
	Accessories.Reset();
	const ADabdabaVehiclePawn* Vehicle = CastChecked<ADabdabaVehiclePawn>(GetOwner());
	const FDabdabaLookVehicleDressRow* Dress = FindDress(this, Vehicle->GetVehicleRowId());
	for (int32 Index = 0; Dress && Index < Dress->Accessories.Num(); ++Index)
	{
		FString Name;
		FString Socket;
		if ((Wanted & (1u << Index)) == 0 || !Dress->Accessories[Index].Split(TEXT("="), &Name, &Socket) || !Vehicle->GetMesh()->DoesSocketExist(FName(*Socket)))
		{
			continue;
		}
		const FString Path = FString::Printf(TEXT("/Game/World/Vehicles/Accessories/SM_%s.SM_%s"), *Name, *Name);
		UStaticMesh* Mesh = FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)) ? LoadObject<UStaticMesh>(nullptr, *Path) : nullptr;
		if (!Mesh)
		{
			continue;
		}
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(GetOwner());
		Part->SetStaticMesh(Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetupAttachment(Vehicle->GetMesh(), FName(*Socket));
		Part->RegisterComponent();
		Accessories.Add(Part);
	}
}
