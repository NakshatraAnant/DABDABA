// Everything a history mission shows: lobby, mission HUD, quiz and "What really happened".

#pragma once

#include "CoreMinimal.h"
#include "History/BharatHistoryTypes.h"
#include "UI/BharatScreen.h"
#include "BharatHistoryMissionScreen.generated.h"

class UBharatHistoryMissionDefinition;
class UBharatHistoryPlayerComponent;

UCLASS()
class BHARAT_API UBharatHistoryMissionScreen : public UBharatScreen
{
	GENERATED_BODY()

public:
	/** During play it is a strip over the game; in the lobby and the debrief it covers the screen. */
	virtual bool IsModal() const override;
	virtual void OnShown() override;

	static UBharatHistoryPlayerComponent* FindPlayer(const APlayerController* Controller);
	/** The speaker's name from the mission that is running; empty for narration. */
	static FText SpeakerName(const UObject* Context, FName Speaker);
	/** The record of what happened, its sources and where historians disagree. Shared with the History app. */
	static UWidget* BuildRecord(const FBharatUI& UI, const UBharatHistoryMissionDefinition& Mission);

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;
	virtual void Poll() override;
	virtual EBharatUIColour GetBackground() const override { return IsModal() ? EBharatUIColour::Ink : EBharatUIColour::Clear; }

private:
	UWidget* BuildLobby(const FBharatUI& UI, const UBharatHistoryMissionDefinition& Mission);
	UWidget* BuildPlay(const FBharatUI& UI, const UBharatHistoryMissionDefinition& Mission);
	UWidget* BuildDebrief(const FBharatUI& UI, const UBharatHistoryMissionDefinition& Mission);
	const UBharatHistoryMissionDefinition* GetMission() const;
	AActor* FindNearby(const UBharatHistoryMissionDefinition& Mission) const;
	void TurnDial(float Direction);

	UFUNCTION() void HandleChanged();

	TArray<int32> Answers;
	bool bAnswersSent = false;
	TWeakObjectPtr<AActor> Nearby;
	UPROPERTY() TObjectPtr<UTextBlock> DialText;
	UPROPERTY() TObjectPtr<UTextBlock> SuspicionText;
	UPROPERTY() TObjectPtr<UBharatCanvas> SuspicionBar;
};
