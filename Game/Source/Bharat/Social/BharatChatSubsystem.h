// Copyright [Working title]. All rights reserved.

#pragma once

#include "Backend/BharatBackendTypes.h"
#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Rules/ChatChannels.h"
#include "Rules/ChatFilter.h"
#include "Social/BharatSocialTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "BharatChatSubsystem.generated.h"

UENUM(BlueprintType)
enum class EBharatChatSendResult : uint8
{
	Sent,
	Empty,
	TooLong,
	TooFast,
	Repeated,
	/** A slur: refused outright. */
	Blocked,
	/** A moderator muted this account's text chat. */
	Muted,
	NotConnected,
	/** Public radio needs a handheld radio; faction radio needs a faction. */
	NoAccess
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatChatLineReceived, const FBharatChatLine&, Line);

/**
 * Text chat over Nakama channels: the whole city, the player's zone ("local"), a crew, faction radio, public radio
 * and direct messages. The filter and flood limits here mirror the backend's and only save the player a refused
 * message; Nakama's before-hook decides. Blocked players never appear.
 */
UCLASS()
class BHARAT_API UBharatChatSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Bharat|Chat")
	EBharatChatSendResult Send(EBharatChatKind Kind, const FString& Text);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Chat")
	EBharatChatSendResult SendDirect(const FString& PeerUserId, const FString& Text);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Chat")
	void OpenDirect(const FString& PeerUserId);

	/** Crew chat: a Nakama group id, or empty to leave. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Chat")
	void SetCrewGroup(const FString& GroupId);

	/** Public radio in MHz (100.0 to 199.9); needs a radio. 0 switches off. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Chat")
	bool SetRadioFrequency(float FrequencyMHz);

	UFUNCTION(BlueprintPure, Category = "Bharat|Chat")
	FString GetRadioFrequencyText() const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Chat")
	bool CanUse(EBharatChatKind Kind) const;

	/** Oldest first. PeerUserId filters direct messages. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Chat")
	TArray<FBharatChatLine> GetLines(EBharatChatKind Kind, const FString& PeerUserId) const;

	/** Recent lines for a report: the target's and the reporter's, "time name: text". */
	TArray<FString> BuildReportExcerpt(const FString& TargetUserId, int32 MaxLines) const;

	/** String-table keys of the quick phrases (tap to send, for players who cannot type or talk). */
	UFUNCTION(BlueprintPure, Category = "Bharat|Chat")
	static TArray<FName> GetQuickPhraseKeys();

	UFUNCTION(BlueprintCallable, Category = "Bharat|Chat")
	void SetMaskProfanity(bool bMask) { bMaskProfanity = bMask; }

	/** Runs the filter. Returns false when the message would be refused; OutText has profanity masked when asked. */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Chat")
	static bool FilterText(const FString& Text, bool bMask, FString& OutText);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Chat")
	FBharatChatLineReceived OnLine;

	static constexpr int32 MaxLines = 400;

private:
	struct FRoom
	{
		FString Target;
		FString ChannelId;
	};

	UFUNCTION() void HandleMessage(const FBharatChatMessage& Message);
	UFUNCTION() void HandleJoined(bool bOk, const FString& Target, const FString& ChannelIdOrReason);
	UFUNCTION() void HandleSession(bool bSignedIn);

	bool Tick(float DeltaSeconds);
	void SetRoom(EBharatChatKind Kind, const FString& Target);
	EBharatChatSendResult SendTo(const FString& ChannelId, const FString& Text);
	EBharatChatSendResult Precheck(const FString& Text) const;
	class UBharatBackendSubsystem* GetBackend() const;

	TMap<EBharatChatKind, FRoom> Rooms;
	/** Direct channels by peer user id. */
	TMap<FString, FString> DirectChannels;
	TMap<FString, FString> PendingDirectText;
	TArray<FBharatChatLine> Lines;
	bharat::rules::FChatRateLimiter Limiter;
	FString CrewGroup;
	int32 RadioDeciMHz = 0;
	bool bMaskProfanity = true;
	FTSTicker::FDelegateHandle TickHandle;
};
