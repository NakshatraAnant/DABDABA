// Copyright DABDABA. All rights reserved.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "LiveOps/DabdabaLiveOpsTypes.h"
#include "Phone/DabdabaPhoneTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaInboxSubsystem.generated.h"

/** One Nakama notification, parsed. */
struct DABDABA_API FDabdabaInboxItem
{
	FString Id;
	int32 Code = 0;
	FString Subject;
	/** Code 110: the flashback session; codes 101-104: the moderators' reason. */
	FString SessionId;
	FString MissionId;
	FString Reason;
	int64 UntilUnix = 0;
};

/**
 * Brings Nakama's persistent notifications to the phone: moderator messages (codes 101 to 104) and flashback invites
 * (110, where tapping Join calls UDabdabaHistorySubsystem::JoinSession). It also raises reminders for live events.
 */
UCLASS()
class DABDABA_API UDabdabaInboxSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 CodeWarn = 101;
	static constexpr int32 CodeMute = 102;
	static constexpr int32 CodeKick = 103;
	static constexpr int32 CodeBan = 104;
	static constexpr int32 CodeHistoryInvite = 110;
	static constexpr float PollSeconds = 15.f;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Phone")
	void CheckNow();

	static bool ParseList(const FString& Json, TArray<FDabdabaInboxItem>& OutItems, FString& OutCursor);
	static FDabdabaPhoneNotification ToPhone(const FDabdabaInboxItem& Item);

private:
	UFUNCTION() void HandleEventSoon(const FDabdabaEventOccurrence& Occurrence);

	bool Tick(float DeltaSeconds);
	void Deliver(const TArray<FDabdabaInboxItem>& Items);
	void DeleteHandled(const TArray<FString>& Ids);

	FTSTicker::FDelegateHandle TickHandle;
	TSet<FString> Seen;
	bool bRequestInFlight = false;
};
