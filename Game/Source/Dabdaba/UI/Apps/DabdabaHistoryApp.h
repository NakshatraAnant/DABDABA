// History: missions, the guide's record of them, and the sheet a heritage site opens.

#pragma once

#include "CoreMinimal.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaHistoryApp.generated.h"

class UDabdabaHistoryMissionDefinition;

/**
 * This client's own mission starts. The backend allows one start a minute and five an hour for each leader (D-227), but
 * the history subsystem reports every refusal with the same words, so the likely reason is worked out here.
 */
struct DABDABA_API FDabdabaHistoryStarts
{
	static constexpr double MinuteSeconds = 60.0;
	static constexpr double HourSeconds = 3600.0;
	static constexpr int32 MaxPerHour = 5;

	static void Note(double NowSeconds);
	/** Friendly words when a recent start explains the refusal, else the reason as given. */
	static FText Explain(const FText& Reason, double NowSeconds);
	/** Seconds until a start should work again; 0 when it should work now. The start being explained is the newest one. */
	static int32 SecondsToWait(const TArray<double>& EarlierStarts, double NowSeconds);
	static void Reset();
};

UCLASS()
class DABDABA_API UDabdabaHistoryApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("History"); }

private:
	UFUNCTION() void HandleProgress();
	FName Open;
};

/** What a mission is about, before anyone joins. The argument is the mission id. */
UCLASS()
class DABDABA_API UDabdabaHistoryOfferScreen : public UDabdabaAppScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("HistoryOffer"); }
	virtual bool GoesBackToPhone() const override { return false; }
};
