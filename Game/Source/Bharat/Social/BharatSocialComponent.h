// Copyright [Working title]. All rights reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"

#include "BharatSocialComponent.generated.h"

class APlayerState;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBharatSocialAccessChanged);
DECLARE_DELEGATE_TwoParams(FBharatClipReady, const FString& /*ClipId*/, const FString& /*Reason*/);

/**
 * What the dedicated server tells one player about social access, on ABharatPlayerController and replicated to its
 * owner only: the city's id for chat rooms, the faction radio room (derived from a server-side key, so other players
 * cannot compute it) and whether the character carries a radio. It also captures the 60-second clip for a report.
 */
UCLASS(ClassGroup = (Bharat), meta = (BlueprintSpawnableComponent))
class BHARAT_API UBharatSocialComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBharatSocialComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static UBharatSocialComponent* GetLocal(const UObject* WorldContext);

	UFUNCTION(BlueprintPure, Category = "Bharat|Social") const FString& GetCityId() const { return CityId; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Social") const FString& GetFactionRoom() const { return FactionRoom; }
	UFUNCTION(BlueprintPure, Category = "Bharat|Social") bool HasRadio() const { return bHasRadio; }

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Social") FBharatSocialAccessChanged OnAccessChanged;

	/** Client: freezes the last 60 seconds around the target on the server and returns a clip id for report_player. */
	void CaptureClip(const FString& TargetUserId, FBharatClipReady OnReady);

	/** Client: after report_player returned an id, the server writes the clip and attaches it. */
	void AttachClip(const FString& ReportId, const FString& ClipId, const TArray<FString>& ChatLog);

	/**
	 * Client: this player just spoke or typed, or heard UserId do so. Talking counts as an interaction in the random-killing
	 * check (UBharatWantedComponent::NoteInteraction), so one client's word is never enough: the server needs the speaker
	 * to have said it and the listener to have heard it within a few seconds, with both standing close together.
	 */
	void NoteSpoke();
	void NoteHeard(const FString& UserId);

	/** Both halves of one exchange, close enough in time and space to count. */
	static bool IsRealExchange(double SpokeAt, double HeardAt, double DistanceCm);

	static constexpr double ExchangeWindowSeconds = 10.0;
	static constexpr double ExchangeDistanceCm = 3000.0;
	static constexpr double TalkReportSeconds = 2.0;
	static constexpr double ClipCooldownSeconds = 20.0;
	static constexpr int32 MaxChatLogLines = 50;

protected:
	UFUNCTION(Server, Reliable, WithValidation)
	void ServerCaptureClip(const FString& TargetUserId);

	UFUNCTION(Client, Reliable)
	void ClientClipReady(const FString& ClipId, const FString& Reason);

	UFUNCTION(Server, Reliable, WithValidation)
	void ServerAttachClip(const FString& ReportId, const FString& ClipId, const TArray<FString>& ChatLog);

	UFUNCTION(Server, Reliable)
	void ServerNoteSpoke();

	UFUNCTION(Server, Reliable, WithValidation)
	void ServerNoteHeard(const FString& UserId);

	UFUNCTION()
	void OnRep_Access();

private:
	void RefreshAccess();
	void RefreshRadioItem();

	UPROPERTY(ReplicatedUsing = OnRep_Access) FString CityId;
	UPROPERTY(ReplicatedUsing = OnRep_Access) FString FactionRoom;
	UPROPERTY(ReplicatedUsing = OnRep_Access) bool bHasRadio = false;

	FBharatClipReady PendingClip;
	FTimerHandle AccessTimer;
	FTimerHandle RadioTimer;
	void MatchExchange(UBharatSocialComponent* Speaker, double HeardSeconds);

	double LastClipSeconds = -1000.0;
	/** Client side: limits how often talk is reported. */
	double LastSpokeSent = -1000.0;
	TMap<FString, double> LastHeardSent;
	/** Server side: when this player last spoke, and whom they say they heard. */
	double SpokeSeconds = -1000.0;
	TMap<FString, double> HeardFrom;
	/** Clips this player captured and has not attached yet. Only these can be attached. */
	TSet<FString> OpenClips;
};
