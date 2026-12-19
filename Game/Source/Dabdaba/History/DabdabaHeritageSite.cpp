// Copyright DABDABA. All rights reserved.

#include "History/DabdabaHeritageSite.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DabdabaCollision.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "History/DabdabaHistorySubsystem.h"
#include "History/DabdabaHistoryTypes.h"
#include "HAL/PlatformMisc.h"
#include "Law/DabdabaSafeZoneVolume.h"
#include "Net/UnrealNetwork.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "Phone/DabdabaPhoneTypes.h"

#define LOCTEXT_NAMESPACE "DabdabaHistory"

ADabdabaHeritageSite::ADabdabaHeritageSite()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Root);
	Trigger->SetSphereRadius(TriggerRadius);
	Trigger->SetCollisionProfileName(DabdabaCollision::ZoneVolumeProfile);
	Trigger->SetGenerateOverlapEvents(true);

	Plaque = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plaque"));
	Plaque->SetupAttachment(Root);
	Plaque->SetCollisionProfileName(DabdabaCollision::InteractableProfile);
}

void ADabdabaHeritageSite::BeginPlay()
{
	Super::BeginPlay();
	Trigger->SetSphereRadius(TriggerRadius);
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &ADabdabaHeritageSite::HandleBeginOverlap);
	Trigger->OnComponentEndOverlap.AddDynamic(this, &ADabdabaHeritageSite::HandleEndOverlap);

	if (HasAuthority())
	{
		CityServerId = FPlatformMisc::GetEnvironmentVariable(TEXT("DABDABA_SERVER_ID"));
		if (CityServerId.IsEmpty())
		{
			// The same name the server backend uses on a developer machine; the return spot needs one.
			CityServerId = TEXT("local");
		}
		if (bSafeZone && GetWorld())
		{
			// The Law system owns safe zones; the site only adds one of its own size where the site stands.
			FActorSpawnParameters Params;
			Params.Owner = this;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Params.bDeferConstruction = true;
			if (ADabdabaSafeZoneVolume* Zone = GetWorld()->SpawnActor<ADabdabaSafeZoneVolume>(ADabdabaSafeZoneVolume::StaticClass(), GetActorTransform(), Params))
			{
				Zone->Kind = EDabdabaSafeZoneKind::PlaceOfWorship;
				Zone->bUseSphere = true;
				FDabdabaHistoryPlaceRow Place;
				const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
				Zone->DisplayName = History && History->GetPlace(PlaceId, Place) ? FText::FromString(Place.DisplayName) : LOCTEXT("HeritageSite", "Heritage site");
				Zone->FinishSpawning(GetActorTransform());
				if (USphereComponent* Sphere = Zone->GetSphere())
				{
					Sphere->SetSphereRadius(TriggerRadius);
				}
				SpawnedSafeZone = Zone;
			}
		}
	}
}

void ADabdabaHeritageSite::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (SpawnedSafeZone)
	{
		SpawnedSafeZone->Destroy();
		SpawnedSafeZone = nullptr;
	}
	if (UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this))
	{
		History->ClearActiveHeritageSite(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ADabdabaHeritageSite::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADabdabaHeritageSite, CityServerId);
}

FText ADabdabaHeritageSite::GetPlaqueText() const
{
	FDabdabaHistoryPlaceRow Place;
	const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
	if (!History || !History->GetPlace(PlaceId, Place))
	{
		return FText::GetEmpty();
	}
	return FText::Format(LOCTEXT("PlaqueFormat", "{0}\n{1}, {2}\n\n{3}"), FText::FromString(Place.DisplayName), FText::FromString(Place.When),
		FText::FromString(Place.State), FText::FromString(Place.Summary));
}

TArray<FVector> ADabdabaHeritageSite::GetTourStops() const
{
	TArray<FVector> Stops;
	if (TourStops.Num() >= 3)
	{
		for (const FVector& Stop : TourStops)
		{
			Stops.Add(GetActorTransform().TransformPosition(Stop));
		}
		return Stops;
	}
	constexpr int32 RingStops = 4;
	for (int32 Index = 0; Index < RingStops; ++Index)
	{
		const double Angle = UE_DOUBLE_TWO_PI * Index / RingStops;
		Stops.Add(GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * TriggerRadius * 0.6);
	}
	return Stops;
}

bool ADabdabaHeritageSite::ContainsLocation(const FVector& Location) const
{
	return FVector::DistSquared(Location, GetActorLocation()) <= FMath::Square(TriggerRadius);
}

void ADabdabaHeritageSite::HandleBeginOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!Controller)
	{
		return;
	}
	if (HasAuthority() && OffersMission())
	{
		// The phone's history guide shows the offer; the server pushes it so it also reaches players without the guide open.
		FDabdabaPhoneNotification Notification;
		Notification.App = TEXT("history");
		Notification.Title = LOCTEXT("OfferTitle", "Itihaas");
		FDabdabaHistoryPlaceRow Place;
		const UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this);
		const FText PlaceName = History && History->GetPlace(PlaceId, Place) ? FText::FromString(Place.DisplayName) : FText::FromName(PlaceId);
		Notification.Body = FText::Format(LOCTEXT("OfferBody", "A flashback is waiting here: {0}. Open the history guide to step in."), PlaceName);
		UDabdabaPhoneComponent::PushNotification(Controller, Notification);
	}
	if (Controller->IsLocalController())
	{
		if (UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this))
		{
			History->SetActiveHeritageSite(this);
		}
	}
}

void ADabdabaHeritageSite::HandleEndOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (Controller && Controller->IsLocalController())
	{
		if (UDabdabaHistorySubsystem* History = UDabdabaHistorySubsystem::Get(this))
		{
			History->ClearActiveHeritageSite(this);
		}
	}
}

#undef LOCTEXT_NAMESPACE
