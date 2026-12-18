// Copyright [Working title]. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Phone/BharatPhoneTypes.h"

#include "BharatPhoneComponent.generated.h"

class APlayerController;
class APlayerState;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatPhoneNotified, const FBharatPhoneNotificationEntry&, Entry);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatPhoneAppRequested, FName, App, const FString&, ActionId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatContactOffered, const FBharatPhoneContact&, Contact);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatContactsChanged);

UCLASS()
class BHARAT_API UBharatPhoneSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() TArray<FBharatPhoneContact> Contacts;
	UPROPERTY() FName Wallpaper;
};

/**
 * The player's phone, on ABharatPlayerController. The server pushes notifications; the owning client keeps the queue,
 * the contacts and which app is open. The game keeps running behind the phone.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatPhoneComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatPhoneComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	static UBharatPhoneComponent* Get(const APlayerController* Controller);

	/** Contract surface (CONTRACTS.md section 9). Server-callable; on a client it only reaches that client's own phone. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Phone")
	static void PushNotification(APlayerController* Target, const FBharatPhoneNotification& Notification);

	/** Adds a notification raised on this device (an event reminder, an invite from the inbox). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Phone")
	void AddLocalNotification(const FBharatPhoneNotification& Notification, const FString& ActionId);

	/** Opens the phone on an app; None opens the home screen. The UI manager listens to OnAppRequested. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Phone")
	void OpenApp(FName App, const FString& ActionId);

	/** Opens the app a notification belongs to and marks that app read. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Phone")
	void OpenNotification(int32 NotificationId);

	UFUNCTION(BlueprintPure, Category = "Bharat|Phone")
	int32 GetUnreadCount(FName App) const { return Queue.CountUnread(App); }

	UFUNCTION(BlueprintPure, Category = "Bharat|Phone")
	TArray<FBharatPhoneNotificationEntry> GetHistory() const { return Queue.GetHistory(); }

	FBharatNotificationQueue& GetQueue() { return Queue; }

	/** Offers this character's number to a player standing next to them. The other player decides whether to save it. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Phone|Contacts")
	void ShareContact(APlayerState* With);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Phone|Contacts")
	void SaveContact(const FBharatPhoneContact& Contact);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Phone|Contacts")
	void RemoveContact(const FString& UserId);

	UFUNCTION(BlueprintPure, Category = "Bharat|Phone|Contacts")
	const TArray<FBharatPhoneContact>& GetContacts() const { return Contacts; }

	UFUNCTION(BlueprintPure, Category = "Bharat|Phone")
	FName GetWallpaper() const { return Wallpaper; }

	UFUNCTION(BlueprintCallable, Category = "Bharat|Phone")
	void SetWallpaper(FName CosmeticId);

	/** Offers waiting for this player to save or ignore. */
	const TArray<FBharatPhoneContact>& GetContactOffers() const { return ContactOffers; }
	void DismissContactOffer(const FString& UserId);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Phone") FBharatPhoneNotified OnNotified;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Phone") FBharatPhoneAppRequested OnAppRequested;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Phone") FBharatContactOffered OnContactOffered;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Phone") FBharatContactsChanged OnContactsChanged;

	/** Sharing a number means handing it over: both characters must be this close. */
	static constexpr float ShareDistanceCm = 400.f;
	static constexpr double ShareCooldownSeconds = 3.0;

protected:
	UFUNCTION(Client, Reliable)
	void ClientNotify(const FBharatPhoneNotification& Notification);

	UFUNCTION(Server, Reliable, WithValidation)
	void ServerShareContact(APlayerState* With);

	UFUNCTION(Client, Reliable)
	void ClientContactOffered(const FBharatPhoneContact& Contact);

private:
	APlayerController* GetController() const;
	bool IsLocal() const;
	void Persist() const;

	FBharatNotificationQueue Queue;

	UPROPERTY(Transient) TArray<FBharatPhoneContact> Contacts;
	UPROPERTY(Transient) TArray<FBharatPhoneContact> ContactOffers;
	FName Wallpaper;
	double LastShareSeconds = -100.0;
};
