// Screens before the game: sign-in and servers, age, consent, the roleplay code and loading.

#pragma once

#include "Backend/DabdabaBackendTypes.h"
#include "CoreMinimal.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaFrontScreens.generated.h"

UCLASS()
class DABDABA_API UDabdabaTitleScreen : public UDabdabaScreen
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
	virtual UWidget* Build(const FDabdabaUI& UI) override;

private:
	UWidget* BuildSignIn(const FDabdabaUI& UI);
	UWidget* BuildServers(const FDabdabaUI& UI);
	const FDabdabaCharacterSummary* CharacterOn(const FString& ServerId) const;
	void Play();

	UFUNCTION() void HandleLogin(EDabdabaLoginState NewState, const FString& Reason);
	UFUNCTION() void HandleCharacters(bool bOk, const TArray<FDabdabaCharacterSummary>& InCharacters);

	UPROPERTY() TArray<FDabdabaCharacterSummary> Characters;
	bool bCharactersKnown = false;
	FString ChosenServer;
	FText Problem;
};

/** Asks for a birth year in neutral words, so nobody is told which answer opens the game. */
UCLASS()
class DABDABA_API UDabdabaAgeGateScreen : public UDabdabaScreen
{
	GENERATED_BODY()

public:
	/** A birth year a living player could have. */
	static bool IsPlausibleYear(const FString& Text, int32 CurrentYear, int32& OutYear);
	/** True when someone born in this year is 18 for certain. The same rule as Server/nakama/src/domain/age.ts. */
	static bool IsOldEnough(int32 BirthYear, int32 CurrentYear);

protected:
	virtual UWidget* Build(const FDabdabaUI& UI) override;

private:
	void Submit();
	FString YearText;
	bool bRefused = false;
};

/** DPDP Act consent: each optional use is separate, off to begin with, and can be changed later in Settings. */
UCLASS()
class DABDABA_API UDabdabaConsentScreen : public UDabdabaScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* Build(const FDabdabaUI& UI) override;

private:
	void Submit(bool bAnalyticsOn, bool bCrashOn, bool bAdsOn);
	bool bAnalytics = false;
	bool bCrash = false;
	bool bAds = false;
	bool bSent = false;
};

UCLASS()
class DABDABA_API UDabdabaRoleplayCodeScreen : public UDabdabaScreen
{
	GENERATED_BODY()

public:
	/** The code as a list, shared with the loading screen. */
	static UWidget* BuildCode(const FDabdabaUI& UI);

protected:
	virtual UWidget* Build(const FDabdabaUI& UI) override;
};

UCLASS()
class DABDABA_API UDabdabaLoadingScreen : public UDabdabaScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* Build(const FDabdabaUI& UI) override;
};
