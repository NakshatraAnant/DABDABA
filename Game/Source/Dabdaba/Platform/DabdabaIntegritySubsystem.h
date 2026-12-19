// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Backend/DabdabaBackendTypes.h"
#include "Platform/DabdabaPlatformTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaIntegritySubsystem.generated.h"

DECLARE_DELEGATE_TwoParams(FDabdabaIntegrityTokenReady, bool /*bOk*/, const FString& /*TokenOrError*/);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FDabdabaIntegrityTokenReadyDynamic, bool, bOk, const FString&, TokenOrError);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaAgeVerificationChanged, EDabdabaAgeVerification, Verification);

/**
 * Trust signals from Google Play at login: a Play Integrity token for the backend to check (docs/02 anti-cheat table,
 * "Modified apps") and Play age signals. A signal from the phone can only take voice away: granting it needs proof that
 * the backend checks itself, so voice is off for everyone until then (DECISIONS.md D-035, D-223).
 */
UCLASS()
class DABDABA_API UDabdabaIntegritySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Requests a token bound to a server-issued nonce. Runs by itself after each sign-in. */
	void RequestIntegrityToken(const FString& Nonce, FDabdabaIntegrityTokenReady OnReady);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Integrity", meta = (DisplayName = "Request Integrity Token"))
	void RequestIntegrityTokenBP(const FString& Nonce, FDabdabaIntegrityTokenReadyDynamic OnReady);

	/** Asks Play for age signals and reports the result to the backend (account_age_signal). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Integrity")
	void RefreshAgeSignals();

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Integrity")
	EDabdabaAgeVerification GetAgeVerification() const { return AgeVerification; }

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Integrity")
	FDabdabaAgeVerificationChanged OnAgeVerificationChanged;

	/** Maps the platform signal to the game's verification: an age range wholly 18+ is an adult. */
	static EDabdabaAgeVerification Classify(bool bVerified, bool bSupervised, int32 AgeLower, int32 AgeUpper);

private:
	UFUNCTION()
	void HandleLogin(EDabdabaLoginState NewState, const FString& Reason);

	/** Nonce from Nakama, token from Google, answer back to Nakama. Failures never stop the player. */
	void CheckApp();

	void ReportAgeSignal(EDabdabaAgeVerification Verification, int32 AgeLower, int32 AgeUpper);

	EDabdabaAgeVerification AgeVerification = EDabdabaAgeVerification::Unknown;
};
