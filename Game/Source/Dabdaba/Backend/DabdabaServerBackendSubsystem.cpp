// Copyright DABDABA. All rights reserved.

#include "Backend/DabdabaServerBackendSubsystem.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaNakamaClient.h"
#include "Core/DabdabaSettings.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"

bool UDabdabaServerBackendSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Dedicated servers, and the editor (PIE runs its server in the same process). Never in client-only builds.
#if UE_SERVER
	return Super::ShouldCreateSubsystem(Outer);
#else
	return !FPlatformProperties::IsClientOnly() && (IsRunningDedicatedServer() || GIsEditor) && Super::ShouldCreateSubsystem(Outer);
#endif
}

void UDabdabaServerBackendSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const UDabdabaSettings* Settings = UDabdabaSettings::Get();
	FDabdabaNakamaConfig Config;
	Config.BaseUrl = Settings->ResolveNakamaUrl();
	Config.TimeoutSeconds = Settings->RequestTimeoutSeconds;
	Client = MakeShared<FDabdabaNakamaClient>(Config);
	// The http key is a secret: environment only, never ini or code (CLAUDE.md).
	HttpKey = FPlatformMisc::GetEnvironmentVariable(TEXT("DABDABA_NAKAMA_HTTP_KEY"));
	ServerId = FPlatformMisc::GetEnvironmentVariable(TEXT("DABDABA_SERVER_ID"));
	if (ServerId.IsEmpty())
	{
		ServerId = TEXT("local");
	}
	if (HttpKey.IsEmpty())
	{
		UE_LOG(LogDabdabaBackend, Warning, TEXT("DABDABA_NAKAMA_HTTP_KEY is not set: server RPCs are disabled"));
	}
	UE_LOG(LogDabdabaBackend, Log, TEXT("Server backend for %s at %s"), *ServerId, *Config.BaseUrl);
}

void UDabdabaServerBackendSubsystem::Deinitialize()
{
	for (const FTSTicker::FDelegateHandle& Handle : RetryHandles)
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Handle);
	}
	RetryHandles.Reset();
	Client.Reset();
	Super::Deinitialize();
}

float UDabdabaServerBackendSubsystem::RetryDelaySeconds(int32 Attempt)
{
	return 0.5f * FMath::Pow(2.f, static_cast<float>(FMath::Clamp(Attempt - 1, 0, 6)));
}

bool UDabdabaServerBackendSubsystem::IsRetryable(const FDabdabaRpcResult& Result)
{
	if (Result.bOk)
	{
		return false;
	}
	return Result.HttpStatus == 0 || Result.HttpStatus == 408 || Result.HttpStatus == 429 || Result.HttpStatus >= 500;
}

bool UDabdabaServerBackendSubsystem::RequiresIdempotencyKey(const FString& RpcId)
{
	static const TSet<FString> KeyedRpcs = {TEXT("srv_charge"), TEXT("srv_job_task"), TEXT("srv_robbery_payout"),
		TEXT("srv_cash_transfer"), TEXT("srv_bail_pay"), TEXT("srv_police_bonus"), TEXT("srv_item_consume")};
	return KeyedRpcs.Contains(RpcId);
}

void UDabdabaServerBackendSubsystem::CallServerRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, FDabdabaRpcComplete OnComplete)
{
	if (!RpcId.StartsWith(TEXT("srv_")))
	{
		FDabdabaRpcResult Result;
		Result.Reason = TEXT("not_a_server_rpc");
		OnComplete.ExecuteIfBound(Result);
		return;
	}
	if (RequiresIdempotencyKey(RpcId) && !Payload->HasField(TEXT("idempotency_key")))
	{
		Payload->SetStringField(TEXT("idempotency_key"), DabdabaNewIdempotencyKey());
	}
	TSharedRef<FServerCall> Call = MakeShared<FServerCall>();
	Call->RpcId = RpcId;
	// Serialised once: every retry sends byte-identical JSON with the same key.
	Call->PayloadJson = DabdabaBackendJson::Write(Payload);
	Call->OnComplete = MoveTemp(OnComplete);
	++PendingCalls;
	Send(Call);
}

void UDabdabaServerBackendSubsystem::Send(TSharedRef<FServerCall> Call)
{
	if (!Client.IsValid())
	{
		return;
	}
	++Call->Attempt;
	TWeakObjectPtr<UDabdabaServerBackendSubsystem> WeakThis(this);
	Client->CallServerRpc(Call->RpcId, Call->PayloadJson, HttpKey, FDabdabaRpcComplete::CreateLambda([WeakThis, Call](const FDabdabaRpcResult& Result)
	{
		UDabdabaServerBackendSubsystem* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		if (IsRetryable(Result) && Call->Attempt < MaxAttempts && !Self->HttpKey.IsEmpty())
		{
			const float Delay = RetryDelaySeconds(Call->Attempt) * FMath::FRandRange(0.9f, 1.1f);
			UE_LOG(LogDabdabaBackend, Warning, TEXT("%s failed (%d %s), retry %d in %.1f s"), *Call->RpcId, Result.HttpStatus, *Result.Reason, Call->Attempt, Delay);
			Self->RetryHandles.Add(FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis, Call](float)
			{
				if (UDabdabaServerBackendSubsystem* Inner = WeakThis.Get())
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
			UE_LOG(LogDabdabaBackend, Warning, TEXT("%s failed after %d attempt(s): %d %s"), *Call->RpcId, Call->Attempt, Result.HttpStatus, *Result.Reason);
		}
		Call->OnComplete.ExecuteIfBound(Result);
	}));
}

#if DABDABA_WITH_DEBUG_COMMANDS
namespace
{
	FAutoConsoleCommandWithWorldAndArgs GServerBackendStatus(TEXT("Dabdaba.Backend.ServerStatus"), TEXT("Prints whether the server http key is set and pending server calls."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
			if (const UDabdabaServerBackendSubsystem* Server = GameInstance ? GameInstance->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr)
			{
				UE_LOG(LogDabdabaBackend, Display, TEXT("Server %s: http key %s, %d call(s) pending"), *Server->GetServerId(),
					Server->IsConfigured() ? TEXT("set") : TEXT("MISSING"), Server->GetPendingCallCount());
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GServerRpc(TEXT("Dabdaba.Backend.ServerRpc"), TEXT("Dabdaba.Backend.ServerRpc <srv_rpc_id> [json]: calls a server RPC (test builds)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
			UDabdabaServerBackendSubsystem* Server = GameInstance ? GameInstance->GetSubsystem<UDabdabaServerBackendSubsystem>() : nullptr;
			if (!Server || Args.Num() < 1)
			{
				return;
			}
			const FString Json = Args.Num() > 1 ? FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")) : TEXT("{}");
			const TSharedPtr<FJsonObject> Payload = DabdabaBackendJson::ParseObject(Json);
			if (!Payload.IsValid())
			{
				UE_LOG(LogDabdabaBackend, Error, TEXT("Payload is not a JSON object"));
				return;
			}
			const FString RpcId = Args[0];
			Server->CallServerRpc(RpcId, Payload.ToSharedRef(), FDabdabaRpcComplete::CreateLambda([RpcId](const FDabdabaRpcResult& Result)
			{
				UE_LOG(LogDabdabaBackend, Display, TEXT("%s -> ok %d, http %d, reason '%s'"), *RpcId, Result.bOk ? 1 : 0, Result.HttpStatus, *Result.Reason);
			}));
		}));
}
#endif // DABDABA_WITH_DEBUG_COMMANDS
