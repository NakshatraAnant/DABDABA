// Copyright DABDABA. All rights reserved.
//
// Dedicated server to Nakama: srv_* RPCs with the runtime http_key from the DABDABA_NAKAMA_HTTP_KEY environment
// variable (CONTRACTS sections 4, 8 and 9; D-006). Transport failures are retried with the same payload, so a
// money-moving RPC keeps its idempotency_key and Nakama never writes a second ledger row.

#pragma once

#include "Backend/DabdabaBackendTypes.h"
#include "Containers/Ticker.h"
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaServerBackendSubsystem.generated.h"

class FDabdabaNakamaClient;

UCLASS()
class DABDABA_API UDabdabaServerBackendSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * Calls a srv_* RPC. If the payload has no "idempotency_key" and the RPC moves money (srv_charge, srv_job_task,
	 * srv_robbery_payout, srv_cash_transfer, srv_bail_pay, srv_police_bonus), one is added before the first attempt.
	 * Retries up to MaxAttempts on no connection, 408, 429 and 5xx; never on other 4xx answers.
	 */
	void CallServerRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, FDabdabaRpcComplete OnComplete);

	/** True when the http key is set; without it every call fails with "no_http_key". */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Backend|Server")
	bool IsConfigured() const { return !HttpKey.IsEmpty(); }

	/** DABDABA_SERVER_ID (for example mumbai-1); "local" when unset. */
	UFUNCTION(BlueprintPure, Category = "Dabdaba|Backend|Server")
	const FString& GetServerId() const { return ServerId; }

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Backend|Server")
	int32 GetPendingCallCount() const { return PendingCalls; }

	/** Delay before retry number Attempt (1-based), without jitter: 0.5, 1, 2, 4 s. Public for tests. */
	static float RetryDelaySeconds(int32 Attempt);

	/** True for answers worth retrying with the same idempotency key. Public for tests. */
	static bool IsRetryable(const FDabdabaRpcResult& Result);

	/** True for RPCs that move money and so must carry an idempotency key (CONTRACTS section 4). */
	static bool RequiresIdempotencyKey(const FString& RpcId);

	static constexpr int32 MaxAttempts = 5;

private:
	struct FServerCall
	{
		FString RpcId;
		FString PayloadJson;
		FDabdabaRpcComplete OnComplete;
		int32 Attempt = 0;
	};

	void Send(TSharedRef<FServerCall> Call);

	TSharedPtr<FDabdabaNakamaClient> Client;
	FString HttpKey;
	FString ServerId;
	int32 PendingCalls = 0;
	TArray<FTSTicker::FDelegateHandle> RetryHandles;
};
