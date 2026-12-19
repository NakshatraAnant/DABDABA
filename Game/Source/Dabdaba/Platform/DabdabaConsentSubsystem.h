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
 * DPDP section 9 forbids tracking anyone under 18. Analytics and ad personalisation are therefore on only while the
 * signed-in account's own profile says it is an adult, whatever was chosen; signed out or age unknown means off. The birth
 * year from the age gate goes straight to the backend and is never stored on the device.
 */
UCLASS()
class DABDABA_API UDabdabaConsentSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Privacy")
	const FDabdabaConsentState& GetConsent() const { return Effective; }

	/** May this player be asked about analytics and ads at all? False for minors and while the age is unknown. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Privacy")
	bool CanOfferTracking() const;

	/** The birth year typed at the age gate, kept in memory only until the account's profile arrives. */
	void NoteDeclaredBirthYear(int32 BirthYear) { DeclaredBirthYear = BirthYear; }

	/** The same rule as the server: adult for certain, even if the birthday is still to come this year. */
	static bool IsAdultBirthYear(int32 BirthYear, int32 CurrentYear) { return BirthYear > 0 && CurrentYear - BirthYear - 1 >= 18; }

	/** What may really be collected, given the choice and the account. */
	static FDabdabaConsentState ComputeEffective(const FDabdabaConsentState& Wanted, bool bSignedIn, bool bIsAdult);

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
	int32 DeclaredBirthYear = 0;
};
