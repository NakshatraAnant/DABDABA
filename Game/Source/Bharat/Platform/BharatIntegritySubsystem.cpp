// Copyright [Working title]. All rights reserved.

#include "Platform/BharatIntegritySubsystem.h"

#include "Backend/BharatBackendSubsystem.h"
#include "Backend/BharatBackendTypes.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Platform/BharatPlatformBridgeAccess.h"

void UBharatIntegritySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UBharatBackendSubsystem* Backend = IsRunningDedicatedServer() ? nullptr : Collection.InitializeDependency<UBharatBackendSubsystem>())
	{
		Backend->OnLoginStateChanged.AddUniqueDynamic(this, &UBharatIntegritySubsystem::HandleLogin);
	}
}

void UBharatIntegritySubsystem::HandleLogin(EBharatLoginState NewState, const FString&)
{
	if (NewState == EBharatLoginState::SignedOut)
	{
		// The next account on this phone must not inherit the last one's age.
		AgeVerification = EBharatAgeVerification::Unknown;
	}
	else if (NewState == EBharatLoginState::Ready)
	{
		RefreshAgeSignals();
		CheckApp();
	}
}

void UBharatIntegritySubsystem::CheckApp()
{
#if BHARAT_HAS_PLATFORM_BRIDGE
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
	if (!Backend || !GetBharatPlatformBridge())
	{
		return;
	}
	Backend->CallRpc(TEXT("integrity_nonce"), MakeShared<FJsonObject>(), FBharatRpcComplete::CreateWeakLambda(this, [this](const FBharatRpcResult& Result)
	{
		FString Nonce;
		if (!Result.bOk || !Result.Payload.IsValid() || !Result.Payload->TryGetStringField(TEXT("nonce"), Nonce))
		{
			return;
		}
		RequestIntegrityToken(Nonce, FBharatIntegrityTokenReady::CreateWeakLambda(this, [this](bool bOk, const FString& Token)
		{
			UBharatBackendSubsystem* Owner = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
			if (bOk && Owner)
			{
				const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
				Payload->SetStringField(TEXT("token"), Token);
				Owner->CallRpc(TEXT("integrity_submit"), Payload, FBharatRpcComplete::CreateLambda([](const FBharatRpcResult& Answer)
				{
					UE_CLOG(!Answer.bOk, LogBharatPlatform, Warning, TEXT("integrity_submit failed: %s"), *Answer.Reason);
				}));
			}
		}));
	}));
#endif
}

void UBharatIntegritySubsystem::RequestIntegrityToken(const FString& Nonce, FBharatIntegrityTokenReady OnReady)
{
	if (Nonce.Len() < 16)
	{
		// Play requires a base64 nonce of at least 16 bytes; a short one means the backend sent nothing usable.
		OnReady.ExecuteIfBound(false, TEXT("nonce_too_short"));
		return;
	}
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->RequestIntegrityToken(Nonce, UBharatPlatformSettings::Get()->CloudProjectNumber, FBharatIntegrityTokenResult::CreateWeakLambda(this,
			[OnReady](bool bOk, const FString& Token, const FString& Error)
			{
				if (!bOk)
				{
					UE_LOG(LogBharatPlatform, Warning, TEXT("Play Integrity token failed: %s"), *Error);
				}
				OnReady.ExecuteIfBound(bOk, bOk ? Token : Error);
			}));
		return;
	}
#endif
	OnReady.ExecuteIfBound(false, TEXT("integrity_unavailable"));
}

void UBharatIntegritySubsystem::RequestIntegrityTokenBP(const FString& Nonce, FBharatIntegrityTokenReadyDynamic OnReady)
{
	RequestIntegrityToken(Nonce, FBharatIntegrityTokenReady::CreateWeakLambda(this, [OnReady](bool bOk, const FString& Value)
	{
		OnReady.ExecuteIfBound(bOk, Value);
	}));
}

EBharatAgeVerification UBharatIntegritySubsystem::Classify(bool bVerified, bool bSupervised, int32 AgeLower, int32 AgeUpper)
{
	if (bSupervised)
	{
		return EBharatAgeVerification::Supervised;
	}
	if (!bVerified)
	{
		return EBharatAgeVerification::Unknown;
	}
	if (AgeLower >= 18)
	{
		return EBharatAgeVerification::VerifiedAdult;
	}
	// A verified range that reaches below 18 (for example 16-17) is a minor; an empty range is not enough evidence.
	return (AgeUpper > 0 && AgeUpper < 18) || (AgeLower > 0 && AgeLower < 18) ? EBharatAgeVerification::VerifiedMinor : EBharatAgeVerification::Unknown;
}

void UBharatIntegritySubsystem::RefreshAgeSignals()
{
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->RequestAgeSignals(FBharatAgeSignalsResult::CreateWeakLambda(this, [this](EBharatPlatformAgeStatus Status, int32 Lower, int32 Upper)
		{
			const EBharatAgeVerification Result = Classify(Status == EBharatPlatformAgeStatus::Verified, Status == EBharatPlatformAgeStatus::Supervised, Lower, Upper);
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

void UBharatIntegritySubsystem::ReportAgeSignal(EBharatAgeVerification Verification, int32 AgeLower, int32 AgeUpper)
{
	UBharatBackendSubsystem* Backend = GetGameInstance()->GetSubsystem<UBharatBackendSubsystem>();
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
	Backend->CallRpc(TEXT("account_age_signal"), Payload, FBharatRpcComplete::CreateWeakLambda(this, [](const FBharatRpcResult& Result)
	{
		if (!Result.bOk)
		{
			UE_LOG(LogBharatPlatform, Warning, TEXT("account_age_signal failed: %s"), *Result.Reason);
		}
	}));
}
