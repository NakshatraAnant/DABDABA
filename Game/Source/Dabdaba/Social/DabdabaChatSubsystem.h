// Copyright DABDABA. All rights reserved.

#pragma once

#include "Backend/DabdabaBackendTypes.h"
#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Rules/ChatChannels.h"
#include "Rules/ChatFilter.h"
#include "Social/DabdabaSocialTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaChatSubsystem.generated.h"

UENUM(BlueprintType)
enum class EDabdabaChatSendResult : uint8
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

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaChatLineReceived, const FDabdabaChatLine&, Line);

/**
 * Text chat over Nakama channels: the whole city, the player's zone ("local"), a crew, faction radio, public radio
 * and direct messages. The filter and flood limits here mirror the backend's and only save the player a refused
 * message; Nakama's before-hook decides. Blocked players never appear.
 */
UCLASS()
class DABDABA_API UDabdabaChatSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Chat")
	EDabdabaChatSendResult Send(EDabdabaChatKind Kind, const FString& Text);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Chat")
	EDabdabaChatSendResult SendDirect(const FString& PeerUserId, const FString& Text);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Chat")
	void OpenDirect(const FString& PeerUserId);

	/** Crew chat: a Nakama group id, or empty to leave. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Chat")
	void SetCrewGroup(const FString& GroupId);

	/** Public radio in MHz (100.0 to 199.9); needs a radio. 0 switches off. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Chat")
	bool SetRadioFrequency(float FrequencyMHz);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Chat")
	FString GetRadioFrequencyText() const;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Chat")
	bool CanUse(EDabdabaChatKind Kind) const;

	/** Oldest first. PeerUserId filters direct messages. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Chat")
	TArray<FDabdabaChatLine> GetLines(EDabdabaChatKind Kind, const FString& PeerUserId) const;

	/** Recent lines for a report: the target's and the reporter's, "time name: text". */
	TArray<FString> BuildReportExcerpt(const FString& TargetUserId, int32 MaxLines) const;

	/** String-table keys of the quick phrases (tap to send, for players who cannot type or talk). */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Chat")
	static TArray<FName> GetQuickPhraseKeys();

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Chat")
	void SetMaskProfanity(bool bMask) { bMaskProfanity = bMask; }

	/** Runs the filter. Returns false when the message would be refused; OutText has profanity masked when asked. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Chat")
	static bool FilterText(const FString& Text, bool bMask, FString& OutText);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Chat")
	FDabdabaChatLineReceived OnLine;

	static constexpr int32 MaxLines = 400;

private:
	struct FRoom
	{
		FString Target;
		FString ChannelId;
	};

	UFUNCTION() void HandleMessage(const FDabdabaChatMessage& Message);
	UFUNCTION() void HandleJoined(bool bOk, const FString& Target, const FString& ChannelIdOrReason);
	UFUNCTION() void HandleSession(bool bSignedIn);

	bool Tick(float DeltaSeconds);
	void SetRoom(EDabdabaChatKind Kind, const FString& Target);
	EDabdabaChatSendResult SendTo(const FString& ChannelId, const FString& Text);
	EDabdabaChatSendResult Precheck(const FString& Text) const;
	class UDabdabaBackendSubsystem* GetBackend() const;

	TMap<EDabdabaChatKind, FRoom> Rooms;
	/** Direct channels by peer user id. */
	TMap<FString, FString> DirectChannels;
	TMap<FString, FString> PendingDirectText;
	TArray<FDabdabaChatLine> Lines;
	dabdaba::rules::FChatRateLimiter Limiter;
	FString CrewGroup;
	int32 RadioDeciMHz = 0;
	bool bMaskProfanity = true;
	FTSTicker::FDelegateHandle TickHandle;
};
