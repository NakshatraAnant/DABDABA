// Copyright [Working title]. All rights reserved.

#include "History/BharatHeritageSite.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/BharatCollision.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "History/BharatHistorySubsystem.h"
#include "History/BharatHistoryTypes.h"
#include "HAL/PlatformMisc.h"
#include "Law/BharatSafeZoneVolume.h"
#include "Net/UnrealNetwork.h"
#include "Phone/BharatPhoneComponent.h"
#include "Phone/BharatPhoneTypes.h"

#define LOCTEXT_NAMESPACE "BharatHistory"

ABharatHeritageSite::ABharatHeritageSite()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Root);
	Trigger->SetSphereRadius(TriggerRadius);
	Trigger->SetCollisionProfileName(BharatCollision::ZoneVolumeProfile);
	Trigger->SetGenerateOverlapEvents(true);

	Plaque = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Plaque"));
	Plaque->SetupAttachment(Root);
	Plaque->SetCollisionProfileName(BharatCollision::InteractableProfile);
}

void ABharatHeritageSite::BeginPlay()
{
	Super::BeginPlay();
	Trigger->SetSphereRadius(TriggerRadius);
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &ABharatHeritageSite::HandleBeginOverlap);
	Trigger->OnComponentEndOverlap.AddDynamic(this, &ABharatHeritageSite::HandleEndOverlap);

	if (HasAuthority())
	{
		CityServerId = FPlatformMisc::GetEnvironmentVariable(TEXT("BHARAT_SERVER_ID"));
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
			if (ABharatSafeZoneVolume* Zone = GetWorld()->SpawnActor<ABharatSafeZoneVolume>(ABharatSafeZoneVolume::StaticClass(), GetActorTransform(), Params))
			{
				Zone->Kind = EBharatSafeZoneKind::PlaceOfWorship;
				Zone->bUseSphere = true;
				FBharatHistoryPlaceRow Place;
				const UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this);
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

void ABharatHeritageSite::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (SpawnedSafeZone)
	{
		SpawnedSafeZone->Destroy();
		SpawnedSafeZone = nullptr;
	}
	if (UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this))
	{
		History->ClearActiveHeritageSite(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ABharatHeritageSite::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABharatHeritageSite, CityServerId);
}

FText ABharatHeritageSite::GetPlaqueText() const
{
	FBharatHistoryPlaceRow Place;
	const UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this);
	if (!History || !History->GetPlace(PlaceId, Place))
	{
		return FText::GetEmpty();
	}
	return FText::Format(LOCTEXT("PlaqueFormat", "{0}\n{1}, {2}\n\n{3}"), FText::FromString(Place.DisplayName), FText::FromString(Place.When),
		FText::FromString(Place.State), FText::FromString(Place.Summary));
}

bool ABharatHeritageSite::ContainsLocation(const FVector& Location) const
{
	return FVector::DistSquared(Location, GetActorLocation()) <= FMath::Square(TriggerRadius);
}

void ABharatHeritageSite::HandleBeginOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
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
		FBharatPhoneNotification Notification;
		Notification.App = TEXT("history");
		Notification.Title = LOCTEXT("OfferTitle", "Itihaas");
		FBharatHistoryPlaceRow Place;
		const UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this);
		const FText PlaceName = History && History->GetPlace(PlaceId, Place) ? FText::FromString(Place.DisplayName) : FText::FromName(PlaceId);
		Notification.Body = FText::Format(LOCTEXT("OfferBody", "A flashback is waiting here: {0}. Open the history guide to step in."), PlaceName);
		UBharatPhoneComponent::PushNotification(Controller, Notification);
	}
	if (Controller->IsLocalController())
	{
		if (UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this))
		{
			History->SetActiveHeritageSite(this);
		}
	}
}

void ABharatHeritageSite::HandleEndOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32)
{
	const APawn* Pawn = Cast<APawn>(OtherActor);
	const APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (Controller && Controller->IsLocalController())
	{
		if (UBharatHistorySubsystem* History = UBharatHistorySubsystem::Get(this))
		{
			History->ClearActiveHeritageSite(this);
		}
	}
}

#undef LOCTEXT_NAMESPACE
