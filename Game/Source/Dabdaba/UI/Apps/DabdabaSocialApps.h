// Messages, Contacts, Chirp and Camera.

#pragma once

#include "Backend/DabdabaBackendTypes.h"
#include "CoreMinimal.h"
#include "Phone/DabdabaPhoneTypes.h"
#include "Social/DabdabaSocialTypes.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaSocialApps.generated.h"

class UTexture2D;

/** City, zone, crew, faction radio, public radio, direct messages and the phone's notices. */
UCLASS()
class DABDABA_API UDabdabaMessagesApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	virtual void OnClosed() override;
	static const TCHAR* TabKey(EDabdabaChatKind InKind);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Messages"); }

private:
	UFUNCTION() void HandleLine(const FDabdabaChatLine& Line);
	UFUNCTION() void HandleNotified(const FDabdabaPhoneNotificationEntry& Entry);
	void SendDraft();
	void SendText(const FString& Text);
	UWidget* BuildNotices(const FDabdabaUI& UI);

	EDabdabaChatKind Kind = EDabdabaChatKind::Zone;
	FString Peer;
	FString Draft;
	FString Frequency;
	bool bNotices = false;
};

UCLASS()
class DABDABA_API UDabdabaContactsApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Contacts"); }

private:
	UFUNCTION() void HandleChanged();
	UFUNCTION() void HandleOffered(const FDabdabaPhoneContact& Contact);
};

/** The city's public feed: short posts that everyone on the server can read. Text only. */
UCLASS()
class DABDABA_API UDabdabaChirpApp : public UDabdabaAppScreen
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
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Chirp"); }

private:
	UFUNCTION() void HandleJoined(bool bOk, const FString& Target, const FString& ChannelIdOrReason);
	UFUNCTION() void HandleMessage(const FDabdabaChatMessage& Message);
	void Post();

	TArray<FDabdabaChatMessage> Posts;
	FString Room;
	FString ChannelId;
	FString Draft;
	double LastPost = -1000.0;
};

/** Takes a picture of the game without the interface. Pictures stay on the phone. */
UCLASS()
class DABDABA_API UDabdabaCameraApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnClosed() override;
	static FString PhotoFolder();
	static FString PhotoName(const FDateTime& When);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Camera"); }
	virtual EDabdabaUIColour GetBackground() const override { return EDabdabaUIColour::Clear; }

private:
	void Shoot();
	void HandleSaved();
	void ShowInterface(bool bShow);

	FDelegateHandle SavedHandle;
	UPROPERTY() TObjectPtr<UTexture2D> Last;
	FString LastFile;
};
