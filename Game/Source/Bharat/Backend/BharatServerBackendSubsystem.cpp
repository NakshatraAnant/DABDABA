// Copyright [Working title]. All rights reserved.

#include "Backend/BharatServerBackendSubsystem.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatNakamaClient.h"
#include "Core/BharatSettings.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"

bool UBharatServerBackendSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Dedicated servers, and the editor (PIE runs its server in the same process). Never in client-only builds.
#if UE_SERVER
	return Super::ShouldCreateSubsystem(Outer);
#else
	return !FPlatformProperties::IsClientOnly() && (IsRunningDedicatedServer() || GIsEditor) && Super::ShouldCreateSubsystem(Outer);
#endif
}

void UBharatServerBackendSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const UBharatSettings* Settings = UBharatSettings::Get();
	FBharatNakamaConfig Config;
	Config.BaseUrl = Settings->ResolveNakamaUrl();
	Config.TimeoutSeconds = Settings->RequestTimeoutSeconds;
	Client = MakeShared<FBharatNakamaClient>(Config);
	// The http key is a secret: environment only, never ini or code (CLAUDE.md).
	HttpKey = FPlatformMisc::GetEnvironmentVariable(TEXT("BHARAT_NAKAMA_HTTP_KEY"));
	ServerId = FPlatformMisc::GetEnvironmentVariable(TEXT("BHARAT_SERVER_ID"));
	if (ServerId.IsEmpty())
	{
		ServerId = TEXT("local");
	}
	if (HttpKey.IsEmpty())
	{
		UE_LOG(LogBharatBackend, Warning, TEXT("BHARAT_NAKAMA_HTTP_KEY is not set: server RPCs are disabled"));
	}
	UE_LOG(LogBharatBackend, Log, TEXT("Server backend for %s at %s"), *ServerId, *Config.BaseUrl);
}

void UBharatServerBackendSubsystem::Deinitialize()
{
	for (const FTSTicker::FDelegateHandle& Handle : RetryHandles)
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Handle);
	}
	RetryHandles.Reset();
	Client.Reset();
	Super::Deinitialize();
}

float UBharatServerBackendSubsystem::RetryDelaySeconds(int32 Attempt)
{
	return 0.5f * FMath::Pow(2.f, static_cast<float>(FMath::Clamp(Attempt - 1, 0, 6)));
}

bool UBharatServerBackendSubsystem::IsRetryable(const FBharatRpcResult& Result)
{
	if (Result.bOk)
	{
		return false;
	}
	return Result.HttpStatus == 0 || Result.HttpStatus == 408 || Result.HttpStatus == 429 || Result.HttpStatus >= 500;
}

bool UBharatServerBackendSubsystem::RequiresIdempotencyKey(const FString& RpcId)
{
	static const TSet<FString> KeyedRpcs = {TEXT("srv_charge"), TEXT("srv_job_task"), TEXT("srv_robbery_payout"),
		TEXT("srv_cash_transfer"), TEXT("srv_bail_pay"), TEXT("srv_police_bonus"), TEXT("srv_item_consume")};
	return KeyedRpcs.Contains(RpcId);
}

void UBharatServerBackendSubsystem::CallServerRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, FBharatRpcComplete OnComplete)
{
	if (!RpcId.StartsWith(TEXT("srv_")))
	{
		FBharatRpcResult Result;
		Result.Reason = TEXT("not_a_server_rpc");
		OnComplete.ExecuteIfBound(Result);
		return;
	}
	if (RequiresIdempotencyKey(RpcId) && !Payload->HasField(TEXT("idempotency_key")))
	{
		Payload->SetStringField(TEXT("idempotency_key"), BharatNewIdempotencyKey());
	}
	TSharedRef<FServerCall> Call = MakeShared<FServerCall>();
	Call->RpcId = RpcId;
	// Serialised once: every retry sends byte-identical JSON with the same key.
	Call->PayloadJson = BharatBackendJson::Write(Payload);
	Call->OnComplete = MoveTemp(OnComplete);
	++PendingCalls;
	Send(Call);
}

void UBharatServerBackendSubsystem::Send(TSharedRef<FServerCall> Call)
{
	if (!Client.IsValid())
	{
		return;
	}
	++Call->Attempt;
	TWeakObjectPtr<UBharatServerBackendSubsystem> WeakThis(this);
	Client->CallServerRpc(Call->RpcId, Call->PayloadJson, HttpKey, FBharatRpcComplete::CreateLambda([WeakThis, Call](const FBharatRpcResult& Result)
	{
		UBharatServerBackendSubsystem* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		if (IsRetryable(Result) && Call->Attempt < MaxAttempts && !Self->HttpKey.IsEmpty())
		{
			const float Delay = RetryDelaySeconds(Call->Attempt) * FMath::FRandRange(0.9f, 1.1f);
			UE_LOG(LogBharatBackend, Warning, TEXT("%s failed (%d %s), retry %d in %.1f s"), *Call->RpcId, Result.HttpStatus, *Result.Reason, Call->Attempt, Delay);
			Self->RetryHandles.Add(FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis, Call](float)
			{
				if (UBharatServerBackendSubsystem* Inner = WeakThis.Get())
				{
					Inner->Send(Call);
				}
				return false;
			}), Delay));
			return;
		}
		--Self->PendingCalls;
		if (!Result.bOk)
		{
			UE_LOG(LogBharatBackend, Warning, TEXT("%s failed after %d attempt(s): %d %s"), *Call->RpcId, Call->Attempt, Result.HttpStatus, *Result.Reason);
		}
		Call->OnComplete.ExecuteIfBound(Result);
	}));
}

#if BHARAT_WITH_DEBUG_COMMANDS
namespace
{
	FAutoConsoleCommandWithWorldAndArgs GServerBackendStatus(TEXT("Bharat.Backend.ServerStatus"), TEXT("Prints whether the server http key is set and pending server calls."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
			if (const UBharatServerBackendSubsystem* Server = GameInstance ? GameInstance->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr)
			{
				UE_LOG(LogBharatBackend, Display, TEXT("Server %s: http key %s, %d call(s) pending"), *Server->GetServerId(),
					Server->IsConfigured() ? TEXT("set") : TEXT("MISSING"), Server->GetPendingCallCount());
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GServerRpc(TEXT("Bharat.Backend.ServerRpc"), TEXT("Bharat.Backend.ServerRpc <srv_rpc_id> [json]: calls a server RPC (test builds)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
			UBharatServerBackendSubsystem* Server = GameInstance ? GameInstance->GetSubsystem<UBharatServerBackendSubsystem>() : nullptr;
			if (!Server || Args.Num() < 1)
			{
				return;
			}
			const FString Json = Args.Num() > 1 ? FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")) : TEXT("{}");
			const TSharedPtr<FJsonObject> Payload = BharatBackendJson::ParseObject(Json);
			if (!Payload.IsValid())
			{
				UE_LOG(LogBharatBackend, Error, TEXT("Payload is not a JSON object"));
				return;
			}
			const FString RpcId = Args[0];
			Server->CallServerRpc(RpcId, Payload.ToSharedRef(), FBharatRpcComplete::CreateLambda([RpcId](const FBharatRpcResult& Result)
			{
				UE_LOG(LogBharatBackend, Display, TEXT("%s -> ok %d, http %d, reason '%s'"), *RpcId, Result.bOk ? 1 : 0, Result.HttpStatus, *Result.Reason);
			}));
		}));
}
#endif // BHARAT_WITH_DEBUG_COMMANDS
