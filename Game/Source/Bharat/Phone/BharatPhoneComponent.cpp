// Copyright [Working title]. All rights reserved.

#include "Phone/BharatPhoneComponent.h"

#include "Core/BharatComponentInjection.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"

BHARAT_INJECT_COMPONENT(ABharatPlayerController, UBharatPhoneComponent, EBharatInjectWhere::Server);

namespace
{
	const TCHAR* PhoneSlot = TEXT("BharatPhone");
	constexpr int32 MaxContacts = 200;
	constexpr int32 MaxContactOffers = 5;
}

UBharatPhoneComponent::UBharatPhoneComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

APlayerController* UBharatPhoneComponent::GetController() const
{
	return Cast<APlayerController>(GetOwner());
}

bool UBharatPhoneComponent::IsLocal() const
{
	const APlayerController* Controller = GetController();
	return Controller && Controller->IsLocalController();
}

void UBharatPhoneComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocal())
	{
		return;
	}
	if (const UBharatPhoneSave* Saved = Cast<UBharatPhoneSave>(UGameplayStatics::LoadGameFromSlot(PhoneSlot, 0)))
	{
		Contacts = Saved->Contacts;
		Wallpaper = Saved->Wallpaper;
	}
}

void UBharatPhoneComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ContactOffers.Reset();
	Super::EndPlay(Reason);
}

UBharatPhoneComponent* UBharatPhoneComponent::Get(const APlayerController* Controller)
{
	return Controller ? Controller->FindComponentByClass<UBharatPhoneComponent>() : nullptr;
}

void UBharatPhoneComponent::PushNotification(APlayerController* Target, const FBharatPhoneNotification& Notification)
{
	UBharatPhoneComponent* Phone = Get(Target);
	if (!Phone)
	{
		UE_LOG(LogBharatPhone, Verbose, TEXT("No phone on %s for '%s'"), *GetNameSafe(Target), *Notification.Title.ToString());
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

void UBharatPhoneComponent::ClientNotify_Implementation(const FBharatPhoneNotification& Notification)
{
	AddLocalNotification(Notification, FString());
}

void UBharatPhoneComponent::AddLocalNotification(const FBharatPhoneNotification& Notification, const FString& ActionId)
{
	const int32 Id = Queue.Push(Notification, FPlatformTime::Seconds(), ActionId);
	if (const FBharatPhoneNotificationEntry* Entry = Id != 0 ? Queue.Find(Id) : nullptr)
	{
		OnNotified.Broadcast(*Entry);
	}
}

void UBharatPhoneComponent::OpenApp(FName App, const FString& ActionId)
{
	const FName Resolved = App.IsNone() ? App : BharatPhoneApps::Resolve(App);
	if (!Resolved.IsNone())
	{
		Queue.MarkAppRead(Resolved);
	}
	OnAppRequested.Broadcast(Resolved, ActionId);
}

void UBharatPhoneComponent::OpenNotification(int32 NotificationId)
{
	if (const FBharatPhoneNotificationEntry* Entry = Queue.Find(NotificationId))
	{
		const FName App = Entry->Notification.App;
		const FString ActionId = Entry->ActionId;
		Queue.DismissBanner();
		OpenApp(App, ActionId);
	}
}

void UBharatPhoneComponent::ShareContact(APlayerState* With)
{
	if (With)
	{
		ServerShareContact(With);
	}
}

bool UBharatPhoneComponent::ServerShareContact_Validate(APlayerState*)
{
	return true;
}

void UBharatPhoneComponent::ServerShareContact_Implementation(APlayerState* With)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const APlayerController* Mine = GetController();
	const ABharatPlayerState* MyState = Mine ? Mine->GetPlayerState<ABharatPlayerState>() : nullptr;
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
	if (UBharatPhoneComponent* TheirPhone = Get(Theirs))
	{
		FBharatPhoneContact Contact;
		Contact.UserId = MyState->GetNakamaUserId();
		Contact.Name = MyState->GetPublicName().ToString();
		TheirPhone->ClientContactOffered(Contact);
	}
}

void UBharatPhoneComponent::ClientContactOffered_Implementation(const FBharatPhoneContact& Contact)
{
	const bool bKnown = Contacts.ContainsByPredicate([&Contact](const FBharatPhoneContact& Item) { return Item.UserId == Contact.UserId; });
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

void UBharatPhoneComponent::DismissContactOffer(const FString& UserId)
{
	ContactOffers.RemoveAll([&UserId](const FBharatPhoneContact& Item) { return Item.UserId == UserId; });
}

void UBharatPhoneComponent::SaveContact(const FBharatPhoneContact& Contact)
{
	if (Contact.UserId.IsEmpty() || Contacts.Num() >= MaxContacts)
	{
		return;
	}
	DismissContactOffer(Contact.UserId);
	Contacts.RemoveAll([&Contact](const FBharatPhoneContact& Item) { return Item.UserId == Contact.UserId; });
	Contacts.Add(Contact);
	Contacts.Sort([](const FBharatPhoneContact& A, const FBharatPhoneContact& B) { return A.Name < B.Name; });
	Persist();
	OnContactsChanged.Broadcast();
}

void UBharatPhoneComponent::RemoveContact(const FString& UserId)
{
	if (Contacts.RemoveAll([&UserId](const FBharatPhoneContact& Item) { return Item.UserId == UserId; }) > 0)
	{
		Persist();
		OnContactsChanged.Broadcast();
	}
}

void UBharatPhoneComponent::SetWallpaper(FName CosmeticId)
{
	Wallpaper = CosmeticId;
	Persist();
}

void UBharatPhoneComponent::Persist() const
{
	UBharatPhoneSave* Data = Cast<UBharatPhoneSave>(UGameplayStatics::CreateSaveGameObject(UBharatPhoneSave::StaticClass()));
	Data->Contacts = Contacts;
	Data->Wallpaper = Wallpaper;
	UGameplayStatics::SaveGameToSlot(Data, PhoneSlot, 0);
}

#if BHARAT_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GBharatPhoneNotifyCommand(TEXT("Bharat.Phone.Notify"),
	TEXT("Bharat.Phone.Notify <app> <severity 0-3> <text...> - shows a phone notification on the local player"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		if (!Controller || Args.Num() < 3)
		{
			UE_LOG(LogBharatPhone, Display, TEXT("Usage: Bharat.Phone.Notify <app> <severity 0-3> <text...>"));
			return;
		}
		FBharatPhoneNotification Notification;
		Notification.App = FName(*Args[0]);
		Notification.Severity = static_cast<EBharatNotificationSeverity>(FMath::Clamp(FCString::Atoi(*Args[1]), 0, 3));
		Notification.Title = FText::FromString(Args[0]);
		Notification.Body = FText::FromString(FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")));
		UBharatPhoneComponent::PushNotification(Controller, Notification);
	}));

static FAutoConsoleCommandWithWorldAndArgs GBharatPhoneOpenCommand(TEXT("Bharat.Phone.Open"), TEXT("Bharat.Phone.Open [app] - opens the phone"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& Args, UWorld* World)
	{
		if (UBharatPhoneComponent* Phone = UBharatPhoneComponent::Get(World ? World->GetFirstPlayerController() : nullptr))
		{
			Phone->OpenApp(Args.Num() > 0 ? FName(*Args[0]) : NAME_None, FString());
		}
	}));
#endif
