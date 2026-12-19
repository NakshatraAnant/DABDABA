// Copyright DABDABA. All rights reserved.

#include "Look/DabdabaCharacterLookComponent.h"

#include "Character/DabdabaAppearance.h"
#include "Character/DabdabaCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/DabdabaComponentInjection.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Look/DabdabaLookSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "Platform/DabdabaGraphicsTierSubsystem.h"
#include "Vehicles/DabdabaVehiclePawn.h"
#include "World/DabdabaWeatherSubsystem.h"

DABDABA_INJECT_COMPONENT(ADabdabaCharacter, UDabdabaCharacterLookComponent, EDabdabaInjectWhere::Server);

namespace DabdabaCharacterLookPrivate
{
	constexpr float SprintCms = 550.f;

	uint8 ToByte(double Value)
	{
		return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(Value * 255.0), 0, 255));
	}

	const UDabdabaContentSubsystem* ContentOf(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
		return Game ? Game->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
	}

	UDabdabaGraphicsTierSubsystem* TierOf(const UActorComponent& Component)
	{
		const UGameInstance* Game = Component.GetWorld() ? Component.GetWorld()->GetGameInstance() : nullptr;
		return Game ? Game->GetSubsystem<UDabdabaGraphicsTierSubsystem>() : nullptr;
	}
}

UDabdabaCharacterLookComponent::UDabdabaCharacterLookComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Wetness changes over many seconds.
	PrimaryComponentTick.TickInterval = 0.5f;
	SetIsReplicatedByDefault(true);
}

void UDabdabaCharacterLookComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDabdabaCharacterLookComponent, WetByte);
	DOREPLIFETIME(UDabdabaCharacterLookComponent, SweatByte);
}

void UDabdabaCharacterLookComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (UDabdabaGraphicsTierSubsystem* Tier = DabdabaCharacterLookPrivate::TierOf(*this))
	{
		Tier->OnTierChanged.AddUniqueDynamic(this, &UDabdabaCharacterLookComponent::HandleTierChanged);
	}
	ApplyTier();
}

void UDabdabaCharacterLookComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UDabdabaGraphicsTierSubsystem* Tier = DabdabaCharacterLookPrivate::TierOf(*this))
	{
		Tier->OnTierChanged.RemoveDynamic(this, &UDabdabaCharacterLookComponent::HandleTierChanged);
	}
	Super::EndPlay(EndPlayReason);
}

void UDabdabaCharacterLookComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetOwnerRole() == ROLE_Authority)
	{
		UpdateServer(DeltaTime);
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		UpdateMaterials(DeltaTime);
	}
}

bool UDabdabaCharacterLookComponent::IsUnderRoof(const AActor& Actor)
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DabdabaRoof), false, &Actor);
	const FVector Head = Actor.GetActorLocation() + FVector(0.0, 0.0, 90.0);
	return Actor.GetWorld()->LineTraceTestByChannel(Head, Head + FVector(0.0, 0.0, 3000.0), ECC_Visibility, Params);
}

void UDabdabaCharacterLookComponent::UpdateServer(float Seconds)
{
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(GetOwner());
	const UDabdabaWeatherSubsystem* Weather = GetWorld()->GetSubsystem<UDabdabaWeatherSubsystem>();
	if (!Character || !Weather)
	{
		return;
	}
	const ADabdabaVehiclePawn* Vehicle = Cast<ADabdabaVehiclePawn>(Character->GetCurrentVehicle());
	const bool bRoofedVehicle = Vehicle && Vehicle->GetVehicleClass() != EDabdabaVehicleClass::TwoWheeler;
	dabdaba::rules::FBodyAir Air;
	Air.Rain = Weather->GetRainIntensity();
	Air.TemperatureC = Weather->GetTemperatureC();
	Air.Humidity = Weather->GetHumidity();
	// The trace runs only when it matters.
	Air.bSheltered = bRoofedVehicle || (Air.Rain > 0.0 && IsUnderRoof(*Character));
	Air.WaterDepthM = Vehicle ? 0.0 : Weather->GetWaterDepthAt(Character->GetActorLocation() - FVector(0.0, 0.0, 90.0));
	Air.Effort = Vehicle ? 0.0 : Character->GetVelocity().Size2D() / DabdabaCharacterLookPrivate::SprintCms;
	Body = dabdaba::rules::StepBodyWetness(Body, Air, Seconds);
	WetByte = DabdabaCharacterLookPrivate::ToByte(Body.Wet);
	SweatByte = DabdabaCharacterLookPrivate::ToByte(Body.Sweat);
}

void UDabdabaCharacterLookComponent::UpdateMaterials(float Seconds)
{
	const UDabdabaLookSubsystem* Look = UDabdabaLookSubsystem::Get(this);
	const ADabdabaCharacter* Character = Cast<ADabdabaCharacter>(GetOwner());
	const UDabdabaAppearanceComponent* Appearance = Character ? Character->FindComponentByClass<UDabdabaAppearanceComponent>() : nullptr;
	if (!Look || !Appearance)
	{
		return;
	}
	const bool bShow = Look->Feature(TEXT("wet_people")) > 0.f;
	const float Wet = bShow ? (ShownWet < 0.f ? GetWet() : FMath::FInterpTo(ShownWet, GetWet(), Seconds, 1.f)) : 0.f;
	const float Sweat = bShow ? (ShownSweat < 0.f ? GetSweat() : FMath::FInterpTo(ShownSweat, GetSweat(), Seconds, 1.f)) : 0.f;
	const int32 Tone = Appearance->GetAppearance().SkinTone;
	if (Tone == ShownTone && FMath::IsNearlyEqual(Wet, ShownWet, 0.01f) && FMath::IsNearlyEqual(Sweat, ShownSweat, 0.01f))
	{
		return;
	}
	ShownWet = Wet;
	ShownSweat = Sweat;
	ShownTone = Tone;
	Character->ForEachComponent<USkeletalMeshComponent>(false, [this](USkeletalMeshComponent* Mesh)
	{
		Mesh->SetScalarParameterValueOnMaterials(TEXT("BodyWet"), ShownWet);
		Mesh->SetScalarParameterValueOnMaterials(TEXT("BodySweat"), ShownSweat);
		ApplyTone(*Mesh, ShownTone);
	});
}

int32 UDabdabaCharacterLookComponent::PickCrowdTone(const UObject* WorldContext, float Unit)
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterLookPrivate::ContentOf(WorldContext);
	const TArray<const FDabdabaLookSkinRow*> Rows = Content ? Content->GetAllRows<FDabdabaLookSkinRow>(DabdabaLookTables::Skin) : TArray<const FDabdabaLookSkinRow*>();
	int32 Total = 0;
	for (const FDabdabaLookSkinRow* Row : Rows)
	{
		Total += Row->CrowdWeight;
	}
	float Left = Unit * Total;
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		Left -= Rows[Index]->CrowdWeight;
		if (Left < 0.f)
		{
			return Index;
		}
	}
	return FMath::Max(Rows.Num() - 1, 0);
}

void UDabdabaCharacterLookComponent::ApplyTone(USkeletalMeshComponent& Mesh, int32 Tone)
{
	const UDabdabaContentSubsystem* Content = DabdabaCharacterLookPrivate::ContentOf(&Mesh);
	const FName Id(*FString::Printf(TEXT("skin_%02d"), Tone + 1));
	const FDabdabaLookSkinRow* Skin = Content ? Content->FindRow<FDabdabaLookSkinRow>(DabdabaLookTables::Skin, Id) : nullptr;
	if (!Skin)
	{
		return;
	}
	const FDabdabaAppearanceRow* Colour = Content->FindRow<FDabdabaAppearanceRow>(DabdabaCharacterTables::Appearance, Id);
	if (Colour && !Colour->MaterialParam.IsEmpty())
	{
		const FLinearColor Value = UDabdabaAppearanceLibrary::GetOptionColour(*Colour);
		Mesh.SetVectorParameterValueOnMaterials(FName(*Colour->MaterialParam), FVector(Value.R, Value.G, Value.B));
	}
	Mesh.SetScalarParameterValueOnMaterials(TEXT("SkinRoughness"), Skin->Roughness);
	Mesh.SetScalarParameterValueOnMaterials(TEXT("SkinTan"), Skin->Tan);
	Mesh.SetScalarParameterValueOnMaterials(TEXT("SweatGloss"), Skin->SweatGloss);
	if (Skin->ScatterTint.Num() == 3)
	{
		Mesh.SetVectorParameterValueOnMaterials(TEXT("ScatterTint"), FVector(Skin->ScatterTint[0], Skin->ScatterTint[1], Skin->ScatterTint[2]));
	}
}

void UDabdabaCharacterLookComponent::ApplyTier()
{
	const UDabdabaLookSubsystem* Look = UDabdabaLookSubsystem::Get(this);
	if (!Look || !GetOwner())
	{
		return;
	}
	const int32 MinLod = FMath::RoundToInt32(Look->Feature(TEXT("player_min_lod")));
	GetOwner()->ForEachComponent<USkeletalMeshComponent>(false, [MinLod](USkeletalMeshComponent* Mesh) { Mesh->OverrideMinLOD(MinLod); });
}

void UDabdabaCharacterLookComponent::HandleTierChanged(EDabdabaGraphicsTier)
{
	ApplyTier();
	// Show the new tier's wetness on the next tick.
	ShownTone = INDEX_NONE;
}
