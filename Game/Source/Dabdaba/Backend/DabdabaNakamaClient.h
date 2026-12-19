// Copyright DABDABA. All rights reserved.
//
// Thin Nakama client over Unreal's HTTP and WebSockets modules (DECISIONS.md D-005). It knows the Nakama REST and
// realtime protocol and nothing about the game; UDabdabaBackendSubsystem (client) and UDabdabaServerBackendSubsystem
// (dedicated server) own the session, retries and login flow.

#pragma once

#include "Backend/DabdabaBackendTypes.h"
#include "Containers/Ticker.h"
#include "CoreMinimal.h"

class IWebSocket;

struct FDabdabaNakamaConfig
{
	/** For example http://127.0.0.1:7350 or https://nakama.example.in (no trailing slash needed). */
	FString BaseUrl;
	/** Public server key for authenticate and session refresh (Basic auth user name). */
	FString ServerKey;
	float TimeoutSeconds = 10.f;
};

DECLARE_DELEGATE_ThreeParams(FDabdabaNakamaAuthComplete, bool /*bOk*/, const FDabdabaNakamaSession& /*Session*/, const FString& /*Reason*/);

class DABDABA_API FDabdabaNakamaClient : public TSharedFromThis<FDabdabaNakamaClient>
{
public:
	explicit FDabdabaNakamaClient(const FDabdabaNakamaConfig& InConfig);

	const FDabdabaNakamaConfig& GetConfig() const { return Config; }

	/** POST /v2/account/authenticate/device. Nakama accepts ids of 10-128 characters. */
	void AuthenticateDevice(const FString& DeviceId, bool bCreate, FDabdabaNakamaAuthComplete OnComplete);

	/** POST /v2/account/authenticate/google with the Play Games server auth code (or an ID token). */
	void AuthenticateGoogle(const FString& Token, bool bCreate, FDabdabaNakamaAuthComplete OnComplete);

	/** POST /v2/account/session/refresh. */
	void RefreshSession(const FString& RefreshToken, FDabdabaNakamaAuthComplete OnComplete);

	/** POST /v2/session/logout: invalidates both tokens on the server. Fire and forget. */
	void Logout(const FDabdabaNakamaSession& Session);

	/** Client RPC with a user session (bearer token). Payload is raw JSON (sent with ?unwrap). */
	void CallRpc(const FString& RpcId, const FString& PayloadJson, const FString& BearerToken, FDabdabaRpcComplete OnComplete);

	/** Server RPC with the runtime http_key (no user session; CONTRACTS section 4, D-006). */
	void CallServerRpc(const FString& RpcId, const FString& PayloadJson, const FString& HttpKey, FDabdabaRpcComplete OnComplete);

	/** Builds "ws(s)://host:port/ws?lang=en&status=true&token=..." from the HTTP base URL. */
	static FString MakeSocketUrl(const FString& BaseUrl, const FString& Token);

	/** URL-encodes a query value. */
	static FString EncodeQuery(const FString& Value);

private:
	void Authenticate(const FString& Path, const FString& BodyJson, FDabdabaNakamaAuthComplete OnComplete);
	void SendRpc(const FString& Url, const FString& PayloadJson, const FString& AuthorizationHeader, FDabdabaRpcComplete OnComplete);
	FString BasicAuthHeader() const;
	FString Url(const FString& Path) const;

	FDabdabaNakamaConfig Config;
};

DECLARE_DELEGATE_OneParam(FDabdabaSocketStateChanged, EDabdabaSocketState);
DECLARE_DELEGATE_OneParam(FDabdabaSocketChatMessage, const FDabdabaChatMessage&);
DECLARE_DELEGATE_ThreeParams(FDabdabaSocketChannelJoined, bool /*bOk*/, const FString& /*Target*/, const FString& /*ChannelIdOrReason*/);
/** Asked before every (re)connect so the socket always uses a fresh session token. */
DECLARE_DELEGATE_RetVal(FString, FDabdabaSocketTokenProvider);

/**
 * Nakama realtime socket for chat channels. Reconnects with exponential backoff and jitter (1 s doubling to 30 s) and
 * rejoins every channel it was in, so a 4G drop in a tunnel costs the player nothing but a few seconds of chat.
 */
class DABDABA_API FDabdabaNakamaSocket : public TSharedFromThis<FDabdabaNakamaSocket>
{
public:
	FDabdabaNakamaSocket(const FString& InBaseUrl, FDabdabaSocketTokenProvider InTokenProvider);
	~FDabdabaNakamaSocket();

	void Connect();
	/** Closes and stops reconnecting. */
	void Disconnect();

	EDabdabaSocketState GetState() const { return State; }

	void JoinChannel(const FString& Target, EDabdabaChatChannelType Type, bool bPersistence);
	void LeaveChannel(const FString& ChannelId);
	/** Content must be a JSON object; the text filter runs on the server (Nakama before-hook). */
	bool SendChannelMessage(const FString& ChannelId, const TSharedRef<FJsonObject>& Content);

	/** Backoff delay for the Nth consecutive reconnect attempt (0-based), before jitter. Public for tests. */
	static float BackoffSeconds(int32 Attempt);

	FDabdabaSocketStateChanged OnStateChanged;
	FDabdabaSocketChatMessage OnChatMessage;
	FDabdabaSocketChannelJoined OnChannelJoined;

private:
	struct FChannelRequest
	{
		FString Target;
		EDabdabaChatChannelType Type = EDabdabaChatChannelType::Room;
		bool bPersistence = true;
	};

	void SetState(EDabdabaSocketState NewState);
	void ScheduleReconnect();
	void HandleConnected();
	void HandleConnectionError(const FString& Error);
	void HandleClosed(int32 StatusCode, const FString& Reason, bool bWasClean);
	void HandleMessage(const FString& Message);
	void SendEnvelope(const TSharedRef<FJsonObject>& Envelope);
	FString NextCid();
	void SendJoin(const FChannelRequest& Request);

	FString BaseUrl;
	FDabdabaSocketTokenProvider TokenProvider;
	TSharedPtr<IWebSocket> WebSocket;
	EDabdabaSocketState State = EDabdabaSocketState::Disconnected;
	bool bWantConnected = false;
	int32 ReconnectAttempt = 0;
	FTSTicker::FDelegateHandle ReconnectHandle;
	int32 CidCounter = 0;
	/** cid of a pending channel_join to the request, to match the reply. */
	TMap<FString, FChannelRequest> PendingJoins;
	/** Channels we are in: target to request (rejoined after reconnect) and target to channel id. */
	TMap<FString, FChannelRequest> JoinedRequests;
	TMap<FString, FString> ChannelIdsByTarget;
};
