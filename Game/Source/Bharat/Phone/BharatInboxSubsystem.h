// Copyright [Working title]. All rights reserved.

#pragma once

#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "LiveOps/BharatLiveOpsTypes.h"
#include "Phone/BharatPhoneTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "BharatInboxSubsystem.generated.h"

/** One Nakama notification, parsed. */
struct BHARAT_API FBharatInboxItem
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
 * (110, where tapping Join calls UBharatHistorySubsystem::JoinSession). It also raises reminders for live events.
 */
UCLASS()
class BHARAT_API UBharatInboxSubsystem : public UGameInstanceSubsystem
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

	UFUNCTION(BlueprintCallable, Category = "Bharat|Phone")
	void CheckNow();

	static bool ParseList(const FString& Json, TArray<FBharatInboxItem>& OutItems, FString& OutCursor);
	static FBharatPhoneNotification ToPhone(const FBharatInboxItem& Item);

private:
	UFUNCTION() void HandleEventSoon(const FBharatEventOccurrence& Occurrence);

	bool Tick(float DeltaSeconds);
	void Deliver(const TArray<FBharatInboxItem>& Items);
	void DeleteHandled(const TArray<FString>& Ids);

	FTSTicker::FDelegateHandle TickHandle;
	TSet<FString> Seen;
	bool bRequestInFlight = false;
};
