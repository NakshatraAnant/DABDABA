// Copyright DABDABA. All rights reserved.

#include "Phone/DabdabaPhoneComponent.h"

#include "Core/DabdabaComponentInjection.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"

DABDABA_INJECT_COMPONENT(ADabdabaPlayerController, UDabdabaPhoneComponent, EDabdabaInjectWhere::Server);

namespace
{
	const TCHAR* PhoneSlot = TEXT("DabdabaPhone");
	constexpr int32 MaxContacts = 200;
	constexpr int32 MaxContactOffers = 5;
}

UDabdabaPhoneComponent::UDabdabaPhoneComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

APlayerController* UDabdabaPhoneComponent::GetController() const
{
	return Cast<APlayerController>(GetOwner());
}

bool UDabdabaPhoneComponent::IsLocal() const
{
	const APlayerController* Controller = GetController();
	return Controller && Controller->IsLocalController();
}

void UDabdabaPhoneComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocal())
	{
		return;
	}
	if (const UDabdabaPhoneSave* Saved = Cast<UDabdabaPhoneSave>(UGameplayStatics::LoadGameFromSlot(PhoneSlot, 0)))
	{
		Contacts = Saved->Contacts;
		Wallpaper = Saved->Wallpaper;
	}
}

void UDabdabaPhoneComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ContactOffers.Reset();
	Super::EndPlay(Reason);
}

UDabdabaPhoneComponent* UDabdabaPhoneComponent::Get(const APlayerController* Controller)
{
	return Controller ? Controller->FindComponentByClass<UDabdabaPhoneComponent>() : nullptr;
}

void UDabdabaPhoneComponent::PushNotification(APlayerController* Target, const FDabdabaPhoneNotification& Notification)
{
	UDabdabaPhoneComponent* Phone = Get(Target);
	if (!Phone)
	{
		UE_LOG(LogDabdabaPhone, Verbose, TEXT("No phone on %s for '%s'"), *GetNameSafe(Target), *Notification.Title.ToString());
		return;
	}
	if (Phone->IsLocal())
	{
		Phone->AddLocalNotification(Notification, FString());
	}
	else if (Target->HasAuthority())
	{
		Phone->ClientNotify(Notification);
	}
}

void UDabdabaPhoneComponent::ClientNotify_Implementation(const FDabdabaPhoneNotification& Notification)
{
	AddLocalNotification(Notification, FString());
}

void UDabdabaPhoneComponent::AddLocalNotification(const FDabdabaPhoneNotification& Notification, const FString& ActionId)
{
	const int32 Id = Queue.Push(Notification, FPlatformTime::Seconds(), ActionId);
	if (const FDabdabaPhoneNotificationEntry* Entry = Id != 0 ? Queue.Find(Id) : nullptr)
	{
		OnNotified.Broadcast(*Entry);
	}
}

void UDabdabaPhoneComponent::OpenApp(FName App, const FString& ActionId)
{
	const FName Resolved = App.IsNone() ? App : DabdabaPhoneApps::Resolve(App);
	if (!Resolved.IsNone())
	{
		Queue.MarkAppRead(Resolved);
	}
	OnAppRequested.Broadcast(Resolved, ActionId);
}

void UDabdabaPhoneComponent::OpenNotification(int32 NotificationId)
{
	if (const FDabdabaPhoneNotificationEntry* Entry = Queue.Find(NotificationId))
	{
		const FName App = Entry->Notification.App;
		const FString ActionId = Entry->ActionId;
		Queue.DismissBanner();
		OpenApp(App, ActionId);
	}
}

void UDabdabaPhoneComponent::ShareContact(APlayerState* With)
{
	if (With)
	{
		ServerShareContact(With);
	}
}

bool UDabdabaPhoneComponent::ServerShareContact_Validate(APlayerState*)
{
	return true;
}

void UDabdabaPhoneComponent::ServerShareContact_Implementation(APlayerState* With)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const APlayerController* Mine = GetController();
	const ADabdabaPlayerState* MyState = Mine ? Mine->GetPlayerState<ADabdabaPlayerState>() : nullptr;
	APlayerController* Theirs = With ? With->GetPlayerController() : nullptr;
	const APawn* MyPawn = Mine ? Mine->GetPawn() : nullptr;
	const APawn* TheirPawn = Theirs ? Theirs->GetPawn() : nullptr;
	if (!MyState || !Theirs || Theirs == Mine || !MyPawn || !TheirPawn || Now - LastShareSeconds < ShareCooldownSeconds)
	{
		return;
	}
	if (FVector::DistSquared(MyPawn->GetActorLocation(), TheirPawn->GetActorLocation()) > FMath::Square(ShareDistanceCm))
	{
		return;
	}
	LastShareSeconds = Now;
	if (UDabdabaPhoneComponent* TheirPhone = Get(Theirs))
	{
		FDabdabaPhoneContact Contact;
		Contact.UserId = MyState->GetNakamaUserId();
		Contact.Name = MyState->GetPublicName().ToString();
		TheirPhone->ClientContactOffered(Contact);
	}
}

void UDabdabaPhoneComponent::ClientContactOffered_Implementation(const FDabdabaPhoneContact& Contact)
{
	const bool bKnown = Contacts.ContainsByPredicate([&Contact](const FDabdabaPhoneContact& Item) { return Item.UserId == Contact.UserId; });
	if (Contact.UserId.IsEmpty() || bKnown)
	{
		return;
	}
	DismissContactOffer(Contact.UserId);
	if (ContactOffers.Num() >= MaxContactOffers)
	{
		ContactOffers.RemoveAt(0);
	}
	ContactOffers.Add(Contact);
	OnContactOffered.Broadcast(Contact);
}

void UDabdabaPhoneComponent::DismissContactOffer(const FString& UserId)
{
	ContactOffers.RemoveAll([&UserId](const FDabdabaPhoneContact& Item) { return Item.UserId == UserId; });
}

void UDabdabaPhoneComponent::SaveContact(const FDabdabaPhoneContact& Contact)
{
	if (Contact.UserId.IsEmpty() || Contacts.Num() >= MaxContacts)
	{
		return;
	}
	DismissContactOffer(Contact.UserId);
	Contacts.RemoveAll([&Contact](const FDabdabaPhoneContact& Item) { return Item.UserId == Contact.UserId; });
	Contacts.Add(Contact);
	Contacts.Sort([](const FDabdabaPhoneContact& A, const FDabdabaPhoneContact& B) { return A.Name < B.Name; });
	Persist();
	OnContactsChanged.Broadcast();
}

void UDabdabaPhoneComponent::RemoveContact(const FString& UserId)
{
	if (Contacts.RemoveAll([&UserId](const FDabdabaPhoneContact& Item) { return Item.UserId == UserId; }) > 0)
	{
		Persist();
		OnContactsChanged.Broadcast();
	}
}

void UDabdabaPhoneComponent::SetWallpaper(FName CosmeticId)
{
	Wallpaper = CosmeticId;
	Persist();
}

void UDabdabaPhoneComponent::Persist() const
{
	UDabdabaPhoneSave* Data = Cast<UDabdabaPhoneSave>(UGameplayStatics::CreateSaveGameObject(UDabdabaPhoneSave::StaticClass()));
	Data->Contacts = Contacts;
	Data->Wallpaper = Wallpaper;
	UGameplayStatics::SaveGameToSlot(Data, PhoneSlot, 0);
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaPhoneNotifyCommand(TEXT("Dabdaba.Phone.Notify"),
	TEXT("Dabdaba.Phone.Notify <app> <severity 0-3> <text...> - shows a phone notification on the local player"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		if (!Controller || Args.Num() < 3)
		{
			UE_LOG(LogDabdabaPhone, Display, TEXT("Usage: Dabdaba.Phone.Notify <app> <severity 0-3> <text...>"));
			return;
		}
		FDabdabaPhoneNotification Notification;
		Notification.App = FName(*Args[0]);
		Notification.Severity = static_cast<EDabdabaNotificationSeverity>(FMath::Clamp(FCString::Atoi(*Args[1]), 0, 3));
		Notification.Title = FText::FromString(Args[0]);
		Notification.Body = FText::FromString(FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")));
		UDabdabaPhoneComponent::PushNotification(Controller, Notification);
	}));

static FAutoConsoleCommandWithWorldAndArgs GDabdabaPhoneOpenCommand(TEXT("Dabdaba.Phone.Open"), TEXT("Dabdaba.Phone.Open [app] - opens the phone"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& Args, UWorld* World)
	{
		if (UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(World ? World->GetFirstPlayerController() : nullptr))
		{
			Phone->OpenApp(Args.Num() > 0 ? FName(*Args[0]) : NAME_None, FString());
		}
	}));
#endif
