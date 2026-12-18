// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Rules/HeistRules.h"
#include "Subsystems/WorldSubsystem.h"

#include "BharatHeistSubsystem.generated.h"

class ABharatCharacter;
class ABharatHeistStageTrigger;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatHeistStageEvent, FName, HeistId, const FString&, Stage);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBharatHeistFinished, FName, HeistId, bool, bSuccess);

/**
 * Heists on one server (shops.json "heists"): a leader plans, a crew of 3 to 6 joins, then scout, gear, entry, vault and
 * getaway in order. Police hear about it at the alert stage. Loot is decided, split and cooled down by Nakama.
 */
UCLASS()
class BHARAT_API UBharatHeistSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	void PlanHeist(ABharatCharacter* Leader, FName HeistId);
	void Invite(ABharatCharacter* Leader, ABharatCharacter* Player);
	void AnswerInvite(ABharatCharacter* Player, bool bAccept);
	void StartHeist(ABharatCharacter* Leader);
	/** Leaves the crew (choice, arrest, downed, disconnect). The heist fails when fewer than the minimum crew remain. */
	void RemoveMember(ABharatCharacter* Member);

	UFUNCTION(BlueprintPure, Category = "Bharat|Heist")
	bool IsHeistRunning(FName HeistId) const;

	void RegisterTrigger(ABharatHeistStageTrigger* Trigger);
	void UnregisterTrigger(ABharatHeistStageTrigger* Trigger);

	/** Seconds a stage must be held; 0 when reaching the place is enough. */
	float GetStageSeconds(const FString& Stage) const;

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Heist") FBharatHeistStageEvent OnStageStarted;
	UPROPERTY(BlueprintAssignable, Category = "Bharat|Heist") FBharatHeistFinished OnHeistFinished;

private:
	struct FCrew
	{
		int32 Serial = 0;
		FName HeistId;
		TWeakObjectPtr<ABharatCharacter> Leader;
		TArray<TWeakObjectPtr<ABharatCharacter>> Members;
		TArray<TWeakObjectPtr<ABharatCharacter>> Invited;
		bharat::rules::FHeistRules Rules;
		bharat::rules::FHeistRun Run;
		bool bRunning = false;
		double StageHeldS = 0.0;
		double StageStartedS = 0.0;
	};

	void TickHeists();
	void TickCrew(FCrew& Crew, double DeltaS);
	void Advance(FCrew& Crew);
	/** Removes the crew: the reference is dead afterwards. */
	void Finish(FCrew& Crew, bool bSuccess, const FText& Message);
	void RequestPayout(const FCrew& Crew);
	void Publish(const FCrew& Crew, const FText& Message) const;
	FCrew* FindCrewOf(const ABharatCharacter* Character);
	FCrew* FindCrew(int32 Serial);
	const ABharatHeistStageTrigger* FindTrigger(FName HeistId, const FString& Stage) const;
	static FString StageOf(const FCrew& Crew);
	double NowS() const;

	TArray<FCrew> Crews;
	TArray<TWeakObjectPtr<ABharatHeistStageTrigger>> Triggers;
	TMap<FName, int64> LastCompletedUnix;
	FTimerHandle TickTimer;
	int32 NextSerial = 1;
};
