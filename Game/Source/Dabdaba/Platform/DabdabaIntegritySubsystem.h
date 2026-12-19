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
 * "Modified apps") and Play age signals. The age answer is added to the nonce that Google signs into the token, so
 * the backend knows that a genuine, unmodified game read it. Only that opens voice (DECISIONS.md D-808).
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

	/** Asks Play for age signals, then sends the integrity token with the answer signed into it. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Integrity")
	void RefreshAgeSignals();

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Integrity")
	EDabdabaAgeVerification GetAgeVerification() const { return AgeVerification; }

	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Integrity")
	FDabdabaAgeVerificationChanged OnAgeVerificationChanged;

	/** Maps the platform signal to the game's verification: an age range wholly 18+ is an adult. */
	static EDabdabaAgeVerification Classify(bool bVerified, bool bSupervised, int32 AgeLower, int32 AgeUpper);

	/** "unknown", "adult" or "under_18", as the backend expects. */
	static const TCHAR* StatusName(EDabdabaAgeVerification Verification);
	/** Four characters added to the nonce (AGE_CODES in Server/nakama/src/rpc/integrity.ts); four keep it valid base64. */
	static const TCHAR* NonceCode(EDabdabaAgeVerification Verification);

private:
	UFUNCTION()
	void HandleLogin(EDabdabaLoginState NewState, const FString& Reason);

	/** Nonce from Nakama, token from Google, answer back to Nakama. Failures never stop the player. */
	void CheckApp();

	void ReportAgeSignal(EDabdabaAgeVerification Verification);

	EDabdabaAgeVerification AgeVerification = EDabdabaAgeVerification::Unknown;
};
