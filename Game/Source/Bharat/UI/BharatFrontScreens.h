// Screens before the game: sign-in and servers, age, consent, the roleplay code and loading.

#pragma once

#include "Backend/BharatBackendTypes.h"
#include "CoreMinimal.h"
#include "UI/BharatScreen.h"
#include "BharatFrontScreens.generated.h"

UCLASS()
class BHARAT_API UBharatTitleScreen : public UBharatScreen
{
	GENERATED_BODY()

public:
	void ShowProblem(const FText& Problem);
	/** Remembers a problem for the next title screen, after a failed journey. */
	static void SetPendingProblem(const FText& Problem);
	/** Character slots already used on this account. */
	TArray<int32> GetUsedSlots() const;

	virtual void OnShown() override;
	virtual void OnClosed() override;

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;

private:
	UWidget* BuildSignIn(const FBharatUI& UI);
	UWidget* BuildServers(const FBharatUI& UI);
	const FBharatCharacterSummary* CharacterOn(const FString& ServerId) const;
	void Play();

	UFUNCTION() void HandleLogin(EBharatLoginState NewState, const FString& Reason);
	UFUNCTION() void HandleCharacters(bool bOk, const TArray<FBharatCharacterSummary>& InCharacters);

	UPROPERTY() TArray<FBharatCharacterSummary> Characters;
	bool bCharactersKnown = false;
	FString ChosenServer;
	FText Problem;
};

/** Asks for a birth year in neutral words, so nobody is told which answer opens the game. */
UCLASS()
class BHARAT_API UBharatAgeGateScreen : public UBharatScreen
{
	GENERATED_BODY()

public:
	/** A birth year a living player could have. */
	static bool IsPlausibleYear(const FString& Text, int32 CurrentYear, int32& OutYear);

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;

private:
	void Submit();
	FString YearText;
	bool bRefused = false;
};

/** DPDP Act consent: each optional use is separate, off to begin with, and can be changed later in Settings. */
UCLASS()
class BHARAT_API UBharatConsentScreen : public UBharatScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;

private:
	void Submit(bool bAnalyticsOn, bool bCrashOn, bool bAdsOn);
	bool CanTrack() const;
	bool bAnalytics = false;
	bool bCrash = false;
	bool bAds = false;
	bool bSent = false;
};

UCLASS()
class BHARAT_API UBharatRoleplayCodeScreen : public UBharatScreen
{
	GENERATED_BODY()

public:
	/** The code as a list, shared with the loading screen. */
	static UWidget* BuildCode(const FBharatUI& UI);

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;
};

UCLASS()
class BHARAT_API UBharatLoadingScreen : public UBharatScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;
};
