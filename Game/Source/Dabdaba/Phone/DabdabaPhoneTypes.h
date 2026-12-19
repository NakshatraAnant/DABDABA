// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "DabdabaPhoneTypes.generated.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaPhone, Log, All);

/** How strongly a notification asks for attention. Each has its own colour and its own shape (colour-blind safe). */
UENUM(BlueprintType)
enum class EDabdabaNotificationSeverity : uint8
{
	Info,
	Success,
	Warning,
	Urgent
};

/** App ids used by PushNotification senders and the phone's routing. */
namespace DabdabaPhoneApps
{
	inline const FName Map(TEXT("map"));
	inline const FName Jobs(TEXT("jobs"));
	inline const FName Bank(TEXT("bank"));
	inline const FName Messages(TEXT("messages"));
	inline const FName Contacts(TEXT("contacts"));
	inline const FName Chirp(TEXT("chirp"));
	inline const FName Camera(TEXT("camera"));
	inline const FName Store(TEXT("store"));
	inline const FName Faction(TEXT("faction"));
	inline const FName Kaagaz(TEXT("kaagaz"));
	inline const FName Health(TEXT("health"));
	inline const FName Settings(TEXT("settings"));
	inline const FName Taxi(TEXT("taxi"));
	inline const FName Food(TEXT("food"));
	inline const FName History(TEXT("history"));
	inline const FName Wardrobe(TEXT("wardrobe"));
	/** Appears on the home screen once the trunk has been opened. */
	inline const FName Bahi(TEXT("bahi"));

	/** Every app in home-screen order. */
	DABDABA_API const TArray<FName>& All();

	/** Maps aliases used by other systems ("police", "law", "challan"...) to an installed app; unknown ids go to Messages. */
	DABDABA_API FName Resolve(FName App);
}

/** CONTRACTS.md section 9: what any server system sends to a player's phone. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaPhoneNotification
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phone") FName App;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phone") FText Title;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phone") FText Body;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Phone") EDabdabaNotificationSeverity Severity = EDabdabaNotificationSeverity::Info;
};

/** A notification as the phone keeps it. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaPhoneNotificationEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Phone") int32 Id = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Phone") FDabdabaPhoneNotification Notification;
	UPROPERTY(BlueprintReadOnly, Category = "Phone") double ReceivedSeconds = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "Phone") bool bRead = false;
	/** Data the app needs when the notification is tapped (a history session id). Never sent over the game channel. */
	UPROPERTY(BlueprintReadOnly, Category = "Phone") FString ActionId;
};

/**
 * Notification history and the banner shown on the HUD. Banners show one at a time for 4 seconds; an urgent one jumps
 * the line. Plain data with an explicit clock so automation tests can drive it.
 */
struct DABDABA_API FDabdabaNotificationQueue
{
	static constexpr int32 MaxHistory = 50;
	static constexpr double BannerSeconds = 4.0;
	static constexpr double DuplicateWindowSeconds = 2.0;

	/** Returns the entry id, or 0 when it repeats the previous notification within two seconds. */
	int32 Push(const FDabdabaPhoneNotification& Notification, double NowSeconds, const FString& ActionId = FString());

	/** Advances the banner. Returns the entry to show now, or nullptr. */
	const FDabdabaPhoneNotificationEntry* GetBanner(double NowSeconds);

	void DismissBanner();
	void MarkAppRead(FName App);
	int32 CountUnread(FName App = NAME_None) const;

	/** Newest first. */
	const TArray<FDabdabaPhoneNotificationEntry>& GetHistory() const { return History; }
	const FDabdabaPhoneNotificationEntry* Find(int32 Id) const;

private:
	TArray<FDabdabaPhoneNotificationEntry> History;
	TArray<int32> Waiting;
	int32 CurrentBanner = 0;
	double BannerStartedAt = 0.0;
	int32 NextId = 1;
};

/** A saved contact. Only what the other player chose to share: their character name and account id. */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaPhoneContact
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Phone") FString UserId;
	UPROPERTY(BlueprintReadOnly, Category = "Phone") FString Name;
};
