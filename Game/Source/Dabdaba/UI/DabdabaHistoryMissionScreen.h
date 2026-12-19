// Everything a history mission shows: lobby, mission HUD, quiz and "What really happened".

#pragma once

#include "CoreMinimal.h"
#include "History/DabdabaHistoryTypes.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaHistoryMissionScreen.generated.h"

class UDabdabaHistoryMissionDefinition;
class UDabdabaHistoryPlayerComponent;

UCLASS()
class DABDABA_API UDabdabaHistoryMissionScreen : public UDabdabaScreen
{
	GENERATED_BODY()

public:
	/** During play it is a strip over the game; in the lobby and the debrief it covers the screen. */
	virtual bool IsModal() const override;
	virtual void OnShown() override;

	static UDabdabaHistoryPlayerComponent* FindPlayer(const APlayerController* Controller);
	/** The speaker's name from the mission that is running; empty for narration. */
	static FText SpeakerName(const UObject* Context, FName Speaker);
	/** The record of what happened, its sources and where historians disagree. Shared with the History app. */
	static UWidget* BuildRecord(const FDabdabaUI& UI, const UDabdabaHistoryMissionDefinition& Mission);

protected:
	virtual UWidget* Build(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual EDabdabaUIColour GetBackground() const override { return IsModal() ? EDabdabaUIColour::Ink : EDabdabaUIColour::Clear; }

private:
	UWidget* BuildLobby(const FDabdabaUI& UI, const UDabdabaHistoryMissionDefinition& Mission);
	UWidget* BuildPlay(const FDabdabaUI& UI, const UDabdabaHistoryMissionDefinition& Mission);
	UWidget* BuildDebrief(const FDabdabaUI& UI, const UDabdabaHistoryMissionDefinition& Mission);
	const UDabdabaHistoryMissionDefinition* GetMission() const;
	AActor* FindNearby(const UDabdabaHistoryMissionDefinition& Mission) const;
	void TurnDial(float Direction);

	UFUNCTION() void HandleChanged();

	TArray<int32> Answers;
	bool bAnswersSent = false;
	TWeakObjectPtr<AActor> Nearby;
	UPROPERTY() TObjectPtr<UTextBlock> DialText;
	UPROPERTY() TObjectPtr<UTextBlock> SuspicionText;
	UPROPERTY() TObjectPtr<UDabdabaCanvas> SuspicionBar;
};
