// Messages, Contacts, Chirp and Camera.

#pragma once

#include "Backend/BharatBackendTypes.h"
#include "CoreMinimal.h"
#include "Phone/BharatPhoneTypes.h"
#include "Social/BharatSocialTypes.h"
#include "UI/BharatScreen.h"
#include "BharatSocialApps.generated.h"

class UTexture2D;

/** City, zone, crew, faction radio, public radio, direct messages and the phone's notices. */
UCLASS()
class BHARAT_API UBharatMessagesApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	virtual void OnClosed() override;
	static const TCHAR* TabKey(EBharatChatKind InKind);

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Messages"); }

private:
	UFUNCTION() void HandleLine(const FBharatChatLine& Line);
	UFUNCTION() void HandleNotified(const FBharatPhoneNotificationEntry& Entry);
	void SendDraft();
	void SendText(const FString& Text);
	UWidget* BuildNotices(const FBharatUI& UI);

	EBharatChatKind Kind = EBharatChatKind::Zone;
	FString Peer;
	FString Draft;
	FString Frequency;
	bool bNotices = false;
};

UCLASS()
class BHARAT_API UBharatContactsApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Contacts"); }

private:
	UFUNCTION() void HandleChanged();
	UFUNCTION() void HandleOffered(const FBharatPhoneContact& Contact);
};

/** The city's public feed: short posts that everyone on the server can read. Text only. */
UCLASS()
class BHARAT_API UBharatChirpApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	static constexpr int32 MaxPosts = 60;
	static constexpr int32 MaxPostLength = 200;
	static constexpr double PostGapSeconds = 10.0;

	virtual void OnShown() override;
	virtual void OnClosed() override;
	static FString RoomFor(const FString& ServerId) { return TEXT("chirp.") + ServerId; }

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Chirp"); }

private:
	UFUNCTION() void HandleJoined(bool bOk, const FString& Target, const FString& ChannelIdOrReason);
	UFUNCTION() void HandleMessage(const FBharatChatMessage& Message);
	void Post();

	TArray<FBharatChatMessage> Posts;
	FString Room;
	FString ChannelId;
	FString Draft;
	double LastPost = -1000.0;
};

/** Takes a picture of the game without the interface. Pictures stay on the phone. */
UCLASS()
class BHARAT_API UBharatCameraApp : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnClosed() override;
	static FString PhotoFolder();
	static FString PhotoName(const FDateTime& When);

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Camera"); }
	virtual EBharatUIColour GetBackground() const override { return EBharatUIColour::Clear; }

private:
	void Shoot();
	void HandleSaved();
	void ShowInterface(bool bShow);

	FDelegateHandle SavedHandle;
	UPROPERTY() TObjectPtr<UTexture2D> Last;
	FString LastFile;
};
