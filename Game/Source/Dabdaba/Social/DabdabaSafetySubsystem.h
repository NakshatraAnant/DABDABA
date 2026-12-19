// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaSafetySubsystem.generated.h"

class FJsonObject;

UCLASS()
class DABDABA_API UDabdabaSafetySave : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY() TSet<FString> MutedText;
	UPROPERTY() TSet<FString> MutedVoice;
};

/** One report in the moderators' queue (mod_queue). */
USTRUCT(BlueprintType)
struct DABDABA_API FDabdabaModReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Moderation") FString Id;
	UPROPERTY(BlueprintReadOnly, Category = "Moderation") FString ReporterUserId;
	UPROPERTY(BlueprintReadOnly, Category = "Moderation") FString TargetUserId;
	UPROPERTY(BlueprintReadOnly, Category = "Moderation") FString Reason;
	UPROPERTY(BlueprintReadOnly, Category = "Moderation") FString Details;
	UPROPERTY(BlueprintReadOnly, Category = "Moderation") FString ClipUri;
	UPROPERTY(BlueprintReadOnly, Category = "Moderation") FString ChatExcerpt;
	UPROPERTY(BlueprintReadOnly, Category = "Moderation") int64 CreatedUnix = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Moderation") int32 TargetStrikes = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Moderation") int32 ReportsAgainstTarget = 0;
	/** Google Play did not recognise the target's app or phone. A hint, not proof of cheating. */
	UPROPERTY(BlueprintReadOnly, Category = "Moderation") bool bAppSuspicious = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FDabdabaSafetyActionDone, FName, Action, bool, bOk, const FString&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDabdabaSafetyListsChanged);

/**
 * Mute, block and report, available from every place a player's name appears. Muting is local and instant. Blocking
 * is stored by Nakama and hides text, voice and contact both ways. A report carries the 60-second state clip and the
 * recent chat. Moderators get the queue and actions; Nakama checks the moderator role on every call.
 */
UCLASS()
class DABDABA_API UDabdabaSafetySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Safety") void SetTextMuted(const FString& UserId, bool bMuted);
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Safety") void SetVoiceMuted(const FString& UserId, bool bMuted);
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Safety") void SetBlocked(const FString& UserId, bool bBlocked);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Safety") bool IsBlocked(const FString& UserId) const { return Blocked.Contains(UserId); }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Safety") bool IsTextMuted(const FString& UserId) const { return MutedText.Contains(UserId); }
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Safety") bool IsVoiceMuted(const FString& UserId) const { return MutedVoice.Contains(UserId); }
	bool IsTextHidden(const FString& UserId) const { return IsBlocked(UserId) || IsTextMuted(UserId); }
	bool IsVoiceHidden(const FString& UserId) const { return IsBlocked(UserId) || IsVoiceMuted(UserId); }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Safety") TArray<FString> GetBlockedUsers() const { return Blocked.Array(); }

	/** Reason is one of GetReportReasons(). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Safety")
	void ReportPlayer(const FString& TargetUserId, FName Reason, const FString& Details);

	/** The reasons report_player accepts, in display order. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Safety") static TArray<FName> GetReportReasons();

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Moderation") void RefreshModQueue();
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Moderation") const TArray<FDabdabaModReport>& GetModQueue() const { return ModQueue; }

	/** Action is one of GetModActions(). Reason is required; it is recorded with the action. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Moderation")
	void ModAction(const FString& ReportId, const FString& TargetUserId, FName Action, const FString& Reason);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Moderation") static TArray<FName> GetModActions();

	static bool ParseModQueue(const FJsonObject& Payload, TArray<FDabdabaModReport>& Out);

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Safety") FDabdabaSafetyActionDone OnActionDone;
	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Safety") FDabdabaSafetyListsChanged OnListsChanged;

private:
	UFUNCTION() void HandleSession(bool bSignedIn);
	void SendReport(const FString& TargetUserId, FName Reason, const FString& Details, const FString& ClipId, const TArray<FString>& ChatLog);
	void Persist() const;

	TSet<FString> Blocked;
	TSet<FString> MutedText;
	TSet<FString> MutedVoice;
	TArray<FDabdabaModReport> ModQueue;
};
