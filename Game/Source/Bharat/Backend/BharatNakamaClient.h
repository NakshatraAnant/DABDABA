// Copyright [Working title]. All rights reserved.
//
// Thin Nakama client over Unreal's HTTP and WebSockets modules (DECISIONS.md D-005). It knows the Nakama REST and
// realtime protocol and nothing about the game; UBharatBackendSubsystem (client) and UBharatServerBackendSubsystem
// (dedicated server) own the session, retries and login flow.

#pragma once

#include "Backend/BharatBackendTypes.h"
#include "Containers/Ticker.h"
#include "CoreMinimal.h"

class IWebSocket;

struct FBharatNakamaConfig
{
	/** For example http://127.0.0.1:7350 or https://nakama.example.in (no trailing slash needed). */
	FString BaseUrl;
	/** Public server key for authenticate and session refresh (Basic auth user name). */
	FString ServerKey;
	float TimeoutSeconds = 10.f;
};

DECLARE_DELEGATE_ThreeParams(FBharatNakamaAuthComplete, bool /*bOk*/, const FBharatNakamaSession& /*Session*/, const FString& /*Reason*/);

class BHARAT_API FBharatNakamaClient : public TSharedFromThis<FBharatNakamaClient>
{
public:
	explicit FBharatNakamaClient(const FBharatNakamaConfig& InConfig);

	const FBharatNakamaConfig& GetConfig() const { return Config; }

	/** POST /v2/account/authenticate/device. Nakama accepts ids of 10-128 characters. */
	void AuthenticateDevice(const FString& DeviceId, bool bCreate, FBharatNakamaAuthComplete OnComplete);

	/** POST /v2/account/authenticate/google with the Play Games server auth code (or an ID token). */
	void AuthenticateGoogle(const FString& Token, bool bCreate, FBharatNakamaAuthComplete OnComplete);

	/** POST /v2/account/session/refresh. */
	void RefreshSession(const FString& RefreshToken, FBharatNakamaAuthComplete OnComplete);

	/** POST /v2/session/logout: invalidates both tokens on the server. Fire and forget. */
	void Logout(const FBharatNakamaSession& Session);

	/** Client RPC with a user session (bearer token). Payload is raw JSON (sent with ?unwrap). */
	void CallRpc(const FString& RpcId, const FString& PayloadJson, const FString& BearerToken, FBharatRpcComplete OnComplete);

	/** Server RPC with the runtime http_key (no user session; CONTRACTS section 4, D-006). */
	void CallServerRpc(const FString& RpcId, const FString& PayloadJson, const FString& HttpKey, FBharatRpcComplete OnComplete);

	/** Builds "ws(s)://host:port/ws?lang=en&status=true&token=..." from the HTTP base URL. */
	static FString MakeSocketUrl(const FString& BaseUrl, const FString& Token);

	/** URL-encodes a query value. */
	static FString EncodeQuery(const FString& Value);

private:
	void Authenticate(const FString& Path, const FString& BodyJson, FBharatNakamaAuthComplete OnComplete);
	void SendRpc(const FString& Url, const FString& PayloadJson, const FString& AuthorizationHeader, FBharatRpcComplete OnComplete);
	FString BasicAuthHeader() const;
	FString Url(const FString& Path) const;

	FBharatNakamaConfig Config;
};

DECLARE_DELEGATE_OneParam(FBharatSocketStateChanged, EBharatSocketState);
DECLARE_DELEGATE_OneParam(FBharatSocketChatMessage, const FBharatChatMessage&);
DECLARE_DELEGATE_ThreeParams(FBharatSocketChannelJoined, bool /*bOk*/, const FString& /*Target*/, const FString& /*ChannelIdOrReason*/);
/** Asked before every (re)connect so the socket always uses a fresh session token. */
DECLARE_DELEGATE_RetVal(FString, FBharatSocketTokenProvider);

/**
 * Nakama realtime socket for chat channels. Reconnects with exponential backoff and jitter (1 s doubling to 30 s) and
 * rejoins every channel it was in, so a 4G drop in a tunnel costs the player nothing but a few seconds of chat.
 */
class BHARAT_API FBharatNakamaSocket : public TSharedFromThis<FBharatNakamaSocket>
{
public:
	FBharatNakamaSocket(const FString& InBaseUrl, FBharatSocketTokenProvider InTokenProvider);
	~FBharatNakamaSocket();

	void Connect();
	/** Closes and stops reconnecting. */
	void Disconnect();

	EBharatSocketState GetState() const { return State; }

	void JoinChannel(const FString& Target, EBharatChatChannelType Type, bool bPersistence);
	void LeaveChannel(const FString& ChannelId);
	/** Content must be a JSON object; the text filter runs on the server (Nakama before-hook). */
	bool SendChannelMessage(const FString& ChannelId, const TSharedRef<FJsonObject>& Content);

	/** Backoff delay for the Nth consecutive reconnect attempt (0-based), before jitter. Public for tests. */
	static float BackoffSeconds(int32 Attempt);

	FBharatSocketStateChanged OnStateChanged;
	FBharatSocketChatMessage OnChatMessage;
	FBharatSocketChannelJoined OnChannelJoined;

private:
	struct FChannelRequest
	{
		FString Target;
		EBharatChatChannelType Type = EBharatChatChannelType::Room;
		bool bPersistence = true;
	};

	void SetState(EBharatSocketState NewState);
	void ScheduleReconnect();
	void HandleConnected();
	void HandleConnectionError(const FString& Error);
	void HandleClosed(int32 StatusCode, const FString& Reason, bool bWasClean);
	void HandleMessage(const FString& Message);
	void SendEnvelope(const TSharedRef<FJsonObject>& Envelope);
	FString NextCid();
	void SendJoin(const FChannelRequest& Request);

	FString BaseUrl;
	FBharatSocketTokenProvider TokenProvider;
	TSharedPtr<IWebSocket> WebSocket;
	EBharatSocketState State = EBharatSocketState::Disconnected;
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
