// Copyright DABDABA. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Phone/DabdabaPhoneTypes.h"

#include "DabdabaPhoneComponent.generated.h"

class APlayerController;
class APlayerState;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaPhoneNotified, const FDabdabaPhoneNotificationEntry&, Entry);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDabdabaPhoneAppRequested, FName, App, const FString&, ActionId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaContactOffered, const FDabdabaPhoneContact&, Contact);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaContactsChanged);

UCLASS()
class DABDABA_API UDabdabaPhoneSave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() TArray<FDabdabaPhoneContact> Contacts;
	UPROPERTY() FName Wallpaper;
};

/**
 * The player's phone, on ADabdabaPlayerController. The server pushes notifications; the owning client keeps the queue,
 * the contacts and which app is open. The game keeps running behind the phone.
 */
UCLASS(ClassGroup = (Dabdaba), meta = (BlueprintSpawnableComponent))
class DABDABA_API UDabdabaPhoneComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDabdabaPhoneComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	static UDabdabaPhoneComponent* Get(const APlayerController* Controller);

	/** Contract surface (CONTRACTS.md section 9). Server-callable; on a client it only reaches that client's own phone. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Phone")
	static void PushNotification(APlayerController* Target, const FDabdabaPhoneNotification& Notification);

	/** Adds a notification raised on this device (an event reminder, an invite from the inbox). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Phone")
	void AddLocalNotification(const FDabdabaPhoneNotification& Notification, const FString& ActionId);

	/** Opens the phone on an app; None opens the home screen. The UI manager listens to OnAppRequested. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Phone")
	void OpenApp(FName App, const FString& ActionId);

	/** Opens the app a notification belongs to and marks that app read. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Phone")
	void OpenNotification(int32 NotificationId);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Phone")
	int32 GetUnreadCount(FName App) const { return Queue.CountUnread(App); }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Phone")
	TArray<FDabdabaPhoneNotificationEntry> GetHistory() const { return Queue.GetHistory(); }

	FDabdabaNotificationQueue& GetQueue() { return Queue; }

	/** Offers this character's number to a player standing next to them. The other player decides whether to save it. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Phone|Contacts")
	void ShareContact(APlayerState* With);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Phone|Contacts")
	void SaveContact(const FDabdabaPhoneContact& Contact);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Phone|Contacts")
	void RemoveContact(const FString& UserId);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Phone|Contacts")
	const TArray<FDabdabaPhoneContact>& GetContacts() const { return Contacts; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Phone")
	FName GetWallpaper() const { return Wallpaper; }

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Phone")
	void SetWallpaper(FName CosmeticId);

	/** Offers waiting for this player to save or ignore. */
	const TArray<FDabdabaPhoneContact>& GetContactOffers() const { return ContactOffers; }
	void DismissContactOffer(const FString& UserId);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Phone") FDabdabaPhoneNotified OnNotified;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Phone") FDabdabaPhoneAppRequested OnAppRequested;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Phone") FDabdabaContactOffered OnContactOffered;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Phone") FDabdabaContactsChanged OnContactsChanged;

	/** Sharing a number means handing it over: both characters must be this close. */
	static constexpr float ShareDistanceCm = 400.f;
	static constexpr double ShareCooldownSeconds = 3.0;

protected:
	UFUNCTION(Client, Reliable)
	void ClientNotify(const FDabdabaPhoneNotification& Notification);

	UFUNCTION(Server, Reliable, WithValidation)
	void ServerShareContact(APlayerState* With);

	UFUNCTION(Client, Reliable)
	void ClientContactOffered(const FDabdabaPhoneContact& Contact);

private:
	APlayerController* GetController() const;
	bool IsLocal() const;
	void Persist() const;

	FDabdabaNotificationQueue Queue;

	UPROPERTY(Transient) TArray<FDabdabaPhoneContact> Contacts;
	UPROPERTY(Transient) TArray<FDabdabaPhoneContact> ContactOffers;
	FName Wallpaper;
	double LastShareSeconds = -100.0;
};
