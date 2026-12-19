// Copyright DABDABA. All rights reserved.

#pragma once

#include "Backend/DabdabaBackendTypes.h"
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Platform/DabdabaPlatformTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaConsentSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FDabdabaConsentChanged, const FDabdabaConsentState&, Consent);

UCLASS()
class DABDABA_API UDabdabaConsentSave : public USaveGame
{
	GENERATED_BODY()

public:
	/** By Nakama user id, so two accounts on one phone never share a decision. */
	UPROPERTY() TMap<FString, FDabdabaConsentState> ByAccount;
};

/**
 * DPDP Act consent on this device (docs/02_Technical_design.md, "Privacy"). Analytics, crash reports and ad
 * personalisation stay off until the player decides, and a new consent version asks again. During login the decision
 * is passed to UDabdabaBackendSubsystem::SubmitConsent so account_bootstrap records it with the account.
 *
 * Accounts are 18+ only (D-803), so nobody is asked on a child's behalf (DPDP section 9). Nothing optional is collected
 * while signed out. The birth year from the age gate goes straight to the backend and is never stored on the device.
 */
UCLASS()
class DABDABA_API UDabdabaConsentSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Privacy")
	const FDabdabaConsentState& GetConsent() const { return Effective; }

	/** What may really be collected, given the choice and the account. */
	static FDabdabaConsentState ComputeEffective(const FDabdabaConsentState& Wanted, bool bSignedIn);

	/** True when the player has decided on the current consent version. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Privacy")
	bool NeedsConsent() const;

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Privacy")
	void SetConsent(bool bAnalytics, bool bCrashReports, bool bPersonalisedAds);

	/** Withdrawing is as easy as giving (DPDP): turns every optional collection off. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Privacy")
	void WithdrawAll() { SetConsent(false, false, false); }


	UPROPERTY(BlueprintAssignable, Category = "Dabdaba|Privacy")
	FDabdabaConsentChanged OnConsentChanged;

	static const TCHAR* SlotName() { return TEXT("DabdabaConsent"); }

private:
	UFUNCTION() void HandleSession(bool bSignedIn);
	UFUNCTION() void HandleLogin(EDabdabaLoginState NewState, const FString& Reason);
	UFUNCTION() void HandleProfile(const FDabdabaAccountProfile& Profile);
	/** Loads the choice of whoever is signed in and applies what is allowed. */
	void Refresh();
	void Save() const;
	void ApplyToPlatform() const;

	/** The signed-in account's own choice. */
	FDabdabaConsentState Chosen;
	FDabdabaConsentState Effective;
};
