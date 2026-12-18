// Reporting, the moderators' queue and the emote wheel.

#pragma once

#include "CoreMinimal.h"
#include "UI/BharatScreen.h"
#include "BharatSafetyScreens.generated.h"

/** Report, mute or block one player. The argument is "UserId|Name". */
UCLASS()
class BHARAT_API UBharatReportScreen : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	virtual void OnClosed() override;
	static void ParseTarget(const FString& Target, FString& OutUserId, FString& OutName);

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Report"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	UFUNCTION() void HandleDone(FName Action, bool bOk, const FString& Reason);
	FName Chosen;
	FString Details;
	bool bSending = false;
	bool bSent = false;
};

/** Open reports, for moderators only. The server refuses everyone else. */
UCLASS()
class BHARAT_API UBharatModerationScreen : public UBharatAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	virtual void OnClosed() override;

protected:
	virtual UWidget* BuildApp(const FBharatUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Moderation"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	UFUNCTION() void HandleDone(FName Action, bool bOk, const FString& Reason);
	FString Selected;
	FString Reason;
};

/** Eight emotes around a ring, five rings in all, plus quick phrases and hands up. */
UCLASS()
class BHARAT_API UBharatEmoteWheel : public UBharatScreen
{
	GENERATED_BODY()

public:
	static constexpr int32 PerPage = 8;
	static int32 PageCount(int32 Emotes) { return FMath::Max(1, FMath::DivideAndRoundUp(Emotes, PerPage)); }
	/** Centre of a slot around the ring; slot 0 is at the top, going clockwise. */
	static FVector2D SlotOffset(int32 Place, double Radius);

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;
	virtual EBharatUIColour GetBackground() const override { return EBharatUIColour::HudShade; }

private:
	int32 Page = 0;
};
