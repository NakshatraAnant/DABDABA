// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatJailSubsystem.generated.h"

class ABharatCharacter;
class FJsonObject;

UENUM(BlueprintType)
enum class EBharatJailPointKind : uint8
{
	/** Police HQ lock-up where suspects are booked. */
	Lockup,
	/** Where inmates serve their minutes and talk (docs/01_Game_design.md "jail yard"). */
	JailYard,
	/** Where released inmates walk out. */
	Release
};

/** A marker in the level for the lock-up, jail yard spawn and release point. */
UCLASS(Blueprintable)
class BHARAT_API ABharatJailPoint : public AActor
{
	GENERATED_BODY()

public:
	ABharatJailPoint();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bharat|Jail")
	EBharatJailPointKind Kind = EBharatJailPointKind::Lockup;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatInmateEvent, APawn*, Inmate, int32, JailMinutes);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatOtherAdReward, APawn*, Pawn, FName, RewardId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatReleaseEvent, APawn*, Inmate);

/**
 * Booking, jail time and bail (docs/01_Game_design.md "Arrest and court"). Booking calls srv_arrest_record, which
 * returns the record's jail minutes; the inmate waits them out in real minutes in the jail yard or pays bail through
 * srv_bail_pay. Server only.
 */
UCLASS()
class BHARAT_API UBharatJailSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Whether a point is at a lock-up (law.lockup_radius_m). */
	bool IsAtLockup(const FVector& Location) const;

	/** Nearest point of a kind, for the officer's map marker. */
	ABharatJailPoint* FindPoint(EBharatJailPointKind Kind, const FVector& Near) const;

	/** Books a cuffed suspect: arrest record, bonuses, cases closed, FIR cleared, sent to the jail yard. */
	void BookSuspect(APawn* Suspect, APawn* Officer);

	/** Starts a sentence directly (rejoin after a disconnect in jail, tests). */
	void StartSentence(APawn* Inmate, int32 JailMinutes, int32 FirLevel, int64 StartUnix);

	/** Pays bail through srv_bail_pay and releases on success. */
	void PayBail(APawn* Inmate);

	/** One jail minute skipped by a rewarded ad (D-034), at most once per sentence. Returns false if already used. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Bharat|Jail")
	bool ApplyAdMinuteSkip(APawn* Inmate);

	UFUNCTION(BlueprintPure, Category = "Bharat|Jail")
	bool IsJailed(const APawn* Pawn) const;

	UFUNCTION(BlueprintPure, Category = "Bharat|Jail")
	float GetSecondsRemaining(const APawn* Pawn) const;

	void Release(APawn* Inmate, bool bBailed);

	void RegisterPoint(ABharatJailPoint* Point);
	void UnregisterPoint(ABharatJailPoint* Point);

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Jail") FBharatInmateEvent OnInmateJailed;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Jail") FBharatReleaseEvent OnInmateReleased;

	/** A pending ad reward that is not a jail minute (fuel_topup); the vehicle system listens. */
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Jail") FBharatOtherAdReward OnOtherAdReward;

private:
	struct FInmate
	{
		TWeakObjectPtr<APawn> Pawn;
		FString CharacterId;
		int64 StartUnix = 0;
		int32 JailMinutes = 0;
		int32 SkippedMinutes = 0;
		int32 FirLevel = 0;
	};

	void TickSentences();
	void PollAdRewards();
	void HandlePlayerReady(ABharatCharacter* Character, const TSharedPtr<FJsonObject>& SessionPayload);
	FInmate* FindInmate(const APawn* Pawn);
	const FInmate* FindInmate(const APawn* Pawn) const;
	void MovePawnTo(APawn* Pawn, EBharatJailPointKind Kind) const;

	TArray<FInmate> Inmates;
	TArray<TWeakObjectPtr<ABharatJailPoint>> Points;
	FTimerHandle SentenceTimer;
	FTimerHandle AdRewardTimer;
};
