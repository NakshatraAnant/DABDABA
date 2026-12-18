// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Backend/BharatBackendTypes.h"
#include "Platform/BharatPlatformTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "BharatIntegritySubsystem.generated.h"

DECLARE_DELEGATE_TwoParams(FBharatIntegrityTokenReady, bool /*bOk*/, const FString& /*TokenOrError*/);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FBharatIntegrityTokenReadyDynamic, bool, bOk, const FString&, TokenOrError);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatAgeVerificationChanged, EBharatAgeVerification, Verification);

/**
 * Trust signals from Google Play at login: a Play Integrity token for the backend to check (docs/02 anti-cheat table,
 * "Modified apps") and Play age signals. A signal from the phone can only take voice away: granting it needs proof that
 * the backend checks itself, so voice is off for everyone until then (DECISIONS.md D-035, D-223).
 */
UCLASS()
class BHARAT_API UBharatIntegritySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Requests a token bound to a server-issued nonce. Runs by itself after each sign-in. */
	void RequestIntegrityToken(const FString& Nonce, FBharatIntegrityTokenReady OnReady);

	UFUNCTION(BlueprintCallable, Category = "Bharat|Integrity", meta = (DisplayName = "Request Integrity Token"))
	void RequestIntegrityTokenBP(const FString& Nonce, FBharatIntegrityTokenReadyDynamic OnReady);

	/** Asks Play for age signals and reports the result to the backend (account_age_signal). */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Integrity")
	void RefreshAgeSignals();

	UFUNCTION(BlueprintPure, Category = "Bharat|Integrity")
	EBharatAgeVerification GetAgeVerification() const { return AgeVerification; }

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Integrity")
	FBharatAgeVerificationChanged OnAgeVerificationChanged;

	/** Maps the platform signal to the game's verification: an age range wholly 18+ is an adult. */
	static EBharatAgeVerification Classify(bool bVerified, bool bSupervised, int32 AgeLower, int32 AgeUpper);

private:
	UFUNCTION()
	void HandleLogin(EBharatLoginState NewState, const FString& Reason);

	/** Nonce from Nakama, token from Google, answer back to Nakama. Failures never stop the player. */
	void CheckApp();

	void ReportAgeSignal(EBharatAgeVerification Verification, int32 AgeLower, int32 AgeUpper);

	EBharatAgeVerification AgeVerification = EBharatAgeVerification::Unknown;
};
