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
		CheckApp();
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
		RequestIntegrityToken(Nonce, FDabdabaIntegrityTokenReady::CreateWeakLambda(this, [this](bool bOk, const FString& Token)
		{
			UDabdabaBackendSubsystem* Owner = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
			if (bOk && Owner)
			{
				const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
				Payload->SetStringField(TEXT("token"), Token);
				Owner->CallRpc(TEXT("integrity_submit"), Payload, FDabdabaRpcComplete::CreateLambda([](const FDabdabaRpcResult& Answer)
				{
					UE_CLOG(!Answer.bOk, LogDabdabaPlatform, Warning, TEXT("integrity_submit failed: %s"), *Answer.Reason);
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
	if (bSupervised)
	{
		return EDabdabaAgeVerification::Supervised;
	}
	if (!bVerified)
	{
		return EDabdabaAgeVerification::Unknown;
	}
	if (AgeLower >= 18)
	{
		return EDabdabaAgeVerification::VerifiedAdult;
	}
	// A verified range that reaches below 18 (for example 16-17) is a minor; an empty range is not enough evidence.
	return (AgeUpper > 0 && AgeUpper < 18) || (AgeLower > 0 && AgeLower < 18) ? EDabdabaAgeVerification::VerifiedMinor : EDabdabaAgeVerification::Unknown;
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
			ReportAgeSignal(Result, Lower, Upper);
		}));
	}
#endif
}

void UDabdabaIntegritySubsystem::ReportAgeSignal(EDabdabaAgeVerification Verification, int32 AgeLower, int32 AgeUpper)
{
	UDabdabaBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UDabdabaBackendSubsystem>();
	if (!Backend)
	{
		return;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	static const TCHAR* Names[] = {TEXT("unknown"), TEXT("verified_adult"), TEXT("verified_minor"), TEXT("supervised")};
	Payload->SetStringField(TEXT("status"), Names[static_cast<int32>(Verification)]);
	Payload->SetNumberField(TEXT("age_lower"), AgeLower);
	Payload->SetNumberField(TEXT("age_upper"), AgeUpper);
	// The backend sets verified_adult (and so voice_eligible) only from this report; the client never decides it.
	Backend->CallRpc(TEXT("account_age_signal"), Payload, FDabdabaRpcComplete::CreateWeakLambda(this, [](const FDabdabaRpcResult& Result)
	{
		if (!Result.bOk)
		{
			UE_LOG(LogDabdabaPlatform, Warning, TEXT("account_age_signal failed: %s"), *Result.Reason);
		}
	}));
}
