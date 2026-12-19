// Copyright DABDABA. All rights reserved.

#include "Platform/DabdabaIntegritySubsystem.h"

#include "Backend/DabdabaBackendSubsystem.h"
#include "Backend/DabdabaBackendTypes.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Platform/DabdabaPlatformBridgeAccess.h"

void UDabdabaIntegritySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UDabdabaBackendSubsystem* Backend = IsRunningDedicatedServer() ? nullptr : Collection.InitializeDependency<UDabdabaBackendSubsystem>())
	{
		Backend->OnLoginStateChanged.AddUniqueDynamic(this, &UDabdabaIntegritySubsystem::HandleLogin);
	}
}

void UDabdabaIntegritySubsystem::HandleLogin(EDabdabaLoginState NewState, const FString&)
{
	if (NewState == EDabdabaLoginState::SignedOut)
	{
		// The next account on this phone must not inherit the last one's age.
		AgeVerification = EDabdabaAgeVerification::Unknown;
	}
	else if (NewState == EDabdabaLoginState::Ready)
	{
		RefreshAgeSignals();
	}
}

void UDabdabaIntegritySubsystem::CheckApp()
{
#if DABDABA_HAS_PLATFORM_BRIDGE
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	if (!Backend || !GetDabdabaPlatformBridge())
	{
		return;
	}
	Backend->CallRpc(TEXT("integrity_nonce"), MakeShared<FJsonObject>(), FDabdabaRpcComplete::CreateWeakLambda(this, [this](const FDabdabaRpcResult& Result)
	{
		FString Nonce;
		if (!Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetStringField(TEXT("nonce"), Nonce))
		{
			return;
		}
		const EDabdabaAgeVerification Age = AgeVerification;
		RequestIntegrityToken(Nonce + NonceCode(Age), FDabdabaIntegrityTokenReady::CreateWeakLambda(this, [this, Age](bool bOk, const FString& Token)
		{
			UDabdabaBackendSubsystem* Owner = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
			if (bOk && Owner)
			{
				const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
				Payload->SetStringField(TEXT("token"), Token);
				Payload->SetStringField(TEXT("age_status"), StatusName(Age));
				Owner->CallRpc(TEXT("integrity_submit"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [this, Age](const FDabdabaRpcResult& Answer)
				{
					UE_CLOG(!Answer.bOk, LogDabdabaPlatform, Warning, TEXT("integrity_submit failed: %s"), *Answer.Reason);
					UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
					if (Answer.bOk && Backend && Age == EDabdabaAgeVerification::VerifiedAdult)
					{
						// The check may just have opened voice for this account.
						Backend->RefreshProfile();
					}
				}));
			}
		}));
	}));
#endif
}

void UDabdabaIntegritySubsystem::RequestIntegrityToken(const FString& Nonce, FDabdabaIntegrityTokenReady OnReady)
{
	if (Nonce.Len() < 16)
	{
		// Play requires a base64 nonce of at least 16 bytes; a short one means the backend sent nothing usable.
		OnReady.ExecuteIfBound(false, TEXT("nonce_too_short"));
		return;
	}
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->RequestIntegrityToken(Nonce, UDabdabaPlatformSettings::Get()->CloudProjectNumber, FDabdabaIntegrityTokenResult::CreateWeakLambda(this,
			[OnReady](bool bOk, const FString& Token, const FString& Error)
			{
				if (!bOk)
				{
					UE_LOG(LogDabdabaPlatform, Warning, TEXT("Play Integrity token failed: %s"), *Error);
				}
				OnReady.ExecuteIfBound(bOk, bOk ? Token : Error);
			}));
		return;
	}
#endif
	OnReady.ExecuteIfBound(false, TEXT("integrity_unavailable"));
}

void UDabdabaIntegritySubsystem::RequestIntegrityTokenBP(const FString& Nonce, FDabdabaIntegrityTokenReadyDynamic OnReady)
{
	RequestIntegrityToken(Nonce, FDabdabaIntegrityTokenReady::CreateWeakLambda(this, [OnReady](bool bOk, const FString& Value)
	{
		OnReady.ExecuteIfBound(bOk, Value);
	}));
}

EDabdabaAgeVerification UDabdabaIntegritySubsystem::Classify(bool bVerified, bool bSupervised, int32 AgeLower, int32 AgeUpper)
{
	if (!bVerified && !bSupervised)
	{
		return EDabdabaAgeVerification::Unknown;
	}
	if (AgeLower >= 18)
	{
		// A parent's word about a supervised account is not the proof that voice needs.
		return bVerified ? EDabdabaAgeVerification::VerifiedAdult : EDabdabaAgeVerification::Unknown;
	}
	// A range wholly below 18, or a child account without a range. A range that only touches 18 proves nothing.
	return (AgeUpper > 0 && AgeUpper < 18) || (bSupervised && AgeUpper <= 0) ? EDabdabaAgeVerification::Under18 : EDabdabaAgeVerification::Unknown;
}

const TCHAR* UDabdabaIntegritySubsystem::StatusName(EDabdabaAgeVerification Verification)
{
	switch (Verification)
	{
	case EDabdabaAgeVerification::VerifiedAdult: return TEXT("adult");
	case EDabdabaAgeVerification::Under18: return TEXT("under_18");
	default: return TEXT("unknown");
	}
}

const TCHAR* UDabdabaIntegritySubsystem::NonceCode(EDabdabaAgeVerification Verification)
{
	switch (Verification)
	{
	case EDabdabaAgeVerification::VerifiedAdult: return TEXT("_a18");
	case EDabdabaAgeVerification::Under18: return TEXT("_u18");
	default: return TEXT("_unk");
	}
}

void UDabdabaIntegritySubsystem::RefreshAgeSignals()
{
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->RequestAgeSignals(FDabdabaAgeSignalsResult::CreateWeakLambda(this, [this](EDabdabaPlatformAgeStatus Status, int32 Lower, int32 Upper)
		{
			const EDabdabaAgeVerification Result = Classify(Status == EDabdabaPlatformAgeStatus::Verified, Status == EDabdabaPlatformAgeStatus::Supervised, Lower, Upper);
			if (Result != AgeVerification)
			{
				AgeVerification = Result;
				OnAgeVerificationChanged.Broadcast(Result);
			}
			if (Result == EDabdabaAgeVerification::Under18)
			{
				// Reported on its own as well, so it counts even on a phone without Play Integrity.
				ReportAgeSignal(Result);
			}
			CheckApp();
		}));
	}
#endif
}

void UDabdabaIntegritySubsystem::ReportAgeSignal(EDabdabaAgeVerification Verification)
{
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	if (!Backend)
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("status"), StatusName(Verification));
	// This unsigned report can close an account, never open voice. The age range itself stays on the phone.
	Backend->CallRpc(TEXT("account_age_signal"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [](const FDabdabaRpcResult& Result)
	{
		if (!Result.bOk)
		{
			UE_LOG(LogDabdabaPlatform, Warning, TEXT("account_age_signal failed: %s"), *Result.Reason);
		}
	}));
}
