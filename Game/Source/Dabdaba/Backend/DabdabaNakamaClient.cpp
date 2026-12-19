// Copyright DABDABA. All rights reserved.

#include "Backend/DabdabaNakamaClient.h"

#include "Backend/DabdabaBackendJson.h"
#include "HttpModule.h"
#include "IWebSocket.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/Base64.h"
#include "Modules/ModuleManager.h"
#include "WebSocketsModule.h"

FDabdabaNakamaClient::FDabdabaNakamaClient(const FDabdabaNakamaConfig& InConfig)
	: Config(InConfig)
{
	Config.BaseUrl.RemoveFromEnd(TEXT("/"));
}

FString FDabdabaNakamaClient::Url(const FString& Path) const
{
	return Config.BaseUrl + Path;
}

FString FDabdabaNakamaClient::BasicAuthHeader() const
{
	// Nakama authenticates with the server key as the Basic auth user name and an empty password.
	return TEXT("Basic ") + FBase64::Encode(Config.ServerKey + TEXT(":"));
}

FString FDabdabaNakamaClient::EncodeQuery(const FString& Value)
{
	return FGenericPlatformHttp::UrlEncode(Value);
}

FString FDabdabaNakamaClient::MakeSocketUrl(const FString& BaseUrl, const FString& Token)
{
	FString Socket = BaseUrl;
	Socket.RemoveFromEnd(TEXT("/"));
	if (Socket.StartsWith(TEXT("https://")))
	{
		Socket = TEXT("wss://") + Socket.RightChop(8);
	}
	else if (Socket.StartsWith(TEXT("http://")))
	{
		Socket = TEXT("ws://") + Socket.RightChop(7);
	}
	return Socket + TEXT("/ws?lang=en&status=true&token=") + EncodeQuery(Token);
}

void FDabdabaNakamaClient::AuthenticateDevice(const FString& DeviceId, bool bCreate, FDabdabaNakamaAuthComplete OnComplete)
{
	if (DeviceId.Len() < 10 || DeviceId.Len() > 128)
	{
		OnComplete.ExecuteIfBound(false, FDabdabaNakamaSession(), TEXT("bad_device_id"));
		return;
	}
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("id"), DeviceId);
	Authenticate(FString::Printf(TEXT("/v2/account/authenticate/device?create=%s"), bCreate ? TEXT("true") : TEXT("false")), DabdabaBackendJson::Write(Body), MoveTemp(OnComplete));
}

void FDabdabaNakamaClient::AuthenticateGoogle(const FString& Token, bool bCreate, FDabdabaNakamaAuthComplete OnComplete)
{
	if (Token.IsEmpty())
	{
		OnComplete.ExecuteIfBound(false, FDabdabaNakamaSession(), TEXT("no_google_token"));
		return;
	}
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("token"), Token);
	Authenticate(FString::Printf(TEXT("/v2/account/authenticate/google?create=%s"), bCreate ? TEXT("true") : TEXT("false")), DabdabaBackendJson::Write(Body), MoveTemp(OnComplete));
}

void FDabdabaNakamaClient::RefreshSession(const FString& RefreshToken, FDabdabaNakamaAuthComplete OnComplete)
{
	if (RefreshToken.IsEmpty())
	{
		OnComplete.ExecuteIfBound(false, FDabdabaNakamaSession(), TEXT("no_refresh_token"));
		return;
	}
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("token"), RefreshToken);
	Authenticate(TEXT("/v2/account/session/refresh"), DabdabaBackendJson::Write(Body), MoveTemp(OnComplete));
}

void FDabdabaNakamaClient::Authenticate(const FString& Path, const FString& BodyJson, FDabdabaNakamaAuthComplete OnComplete)
{
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Url(Path));
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetHeader(TEXT("Accept"), TEXT("application/json"));
	Request->SetHeader(TEXT("Authorization"), BasicAuthHeader());
	Request->SetContentAsString(BodyJson);
	Request->SetTimeout(Config.TimeoutSeconds);
	Request->OnProcessRequestComplete().BindLambda(
		[OnComplete = MoveTemp(OnComplete)](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			const int32 Status = Response.IsValid() ? Response->GetResponseCode() : 0;
			const FString Body = Response.IsValid() ? Response->GetContentAsString() : FString();
			if (!bConnected || Status == 0)
			{
				OnComplete.ExecuteIfBound(false, FDabdabaNakamaSession(), TEXT("no_connection"));
				return;
			}
			if (Status < 200 || Status >= 300)
			{
				OnComplete.ExecuteIfBound(false, FDabdabaNakamaSession(), DabdabaBackendJson::ExtractErrorReason(Status, Body));
				return;
			}
			FDabdabaNakamaSession Session;
			const TSharedPtr<FJsonObject> Object = DabdabaBackendJson::ParseObject(Body);
			if (!Object.IsValid() || !FDabdabaNakamaSession::FromAuthResponse(*Object, Session))
			{
				OnComplete.ExecuteIfBound(false, FDabdabaNakamaSession(), TEXT("bad_session"));
				return;
			}
			OnComplete.ExecuteIfBound(true, Session, FString());
		});
	if (!Request->ProcessRequest())
	{
		UE_LOG(LogDabdabaBackend, Warning, TEXT("Could not start auth request to %s"), *Path);
	}
}

void FDabdabaNakamaClient::Logout(const FDabdabaNakamaSession& Session)
{
	if (Session.Token.IsEmpty())
	{
		return;
	}
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("token"), Session.Token);
	Body->SetStringField(TEXT("refresh_token"), Session.RefreshToken);
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Url(TEXT("/v2/session/logout")));
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Session.Token);
	Request->SetContentAsString(DabdabaBackendJson::Write(Body));
	Request->SetTimeout(Config.TimeoutSeconds);
	Request->ProcessRequest();
}

void FDabdabaNakamaClient::CallRpc(const FString& RpcId, const FString& PayloadJson, const FString& BearerToken, FDabdabaRpcComplete OnComplete)
{
	if (BearerToken.IsEmpty())
	{
		FDabdabaRpcResult Result;
		Result.Reason = TEXT("unauthenticated");
		OnComplete.ExecuteIfBound(Result);
		return;
	}
	SendRpc(Url(FString::Printf(TEXT("/v2/rpc/%s?unwrap"), *EncodeQuery(RpcId))), PayloadJson, TEXT("Bearer ") + BearerToken, MoveTemp(OnComplete));
}

void FDabdabaNakamaClient::CallServerRpc(const FString& RpcId, const FString& PayloadJson, const FString& HttpKey, FDabdabaRpcComplete OnComplete)
{
	if (HttpKey.IsEmpty())
	{
		FDabdabaRpcResult Result;
		Result.Reason = TEXT("no_http_key");
		OnComplete.ExecuteIfBound(Result);
		return;
	}
	// No Authorization header: server RPCs must not carry a user session (D-006).
	SendRpc(Url(FString::Printf(TEXT("/v2/rpc/%s?unwrap&http_key=%s"), *EncodeQuery(RpcId), *EncodeQuery(HttpKey))), PayloadJson, FString(), MoveTemp(OnComplete));
}

void FDabdabaNakamaClient::SendRpc(const FString& RequestUrl, const FString& PayloadJson, const FString& AuthorizationHeader, FDabdabaRpcComplete OnComplete)
{
	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(RequestUrl);
	Request->SetVerb(TEXT("POST"));
	Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	Request->SetHeader(TEXT("Accept"), TEXT("application/json"));
	if (!AuthorizationHeader.IsEmpty())
	{
		Request->SetHeader(TEXT("Authorization"), AuthorizationHeader);
	}
	Request->SetContentAsString(PayloadJson.IsEmpty() ? TEXT("{}") : PayloadJson);
	Request->SetTimeout(Config.TimeoutSeconds);
	Request->OnProcessRequestComplete().BindLambda(
		[OnComplete = MoveTemp(OnComplete)](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
		{
			const int32 Status = Response.IsValid() ? Response->GetResponseCode() : 0;
			const FString Body = Response.IsValid() ? Response->GetContentAsString() : FString();
			OnComplete.ExecuteIfBound(DabdabaBackendJson::ParseRpcResponse(bConnected, Status, Body));
		});
	if (!Request->ProcessRequest())
	{
		FDabdabaRpcResult Result;
		Result.Reason = TEXT("no_connection");
		OnComplete.ExecuteIfBound(Result);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Realtime socket

FDabdabaNakamaSocket::FDabdabaNakamaSocket(const FString& InBaseUrl, FDabdabaSocketTokenProvider InTokenProvider)
	: BaseUrl(InBaseUrl)
	, TokenProvider(MoveTemp(InTokenProvider))
{
}

FDabdabaNakamaSocket::~FDabdabaNakamaSocket()
{
	bWantConnected = false;
	FTSTicker::GetCoreTicker().RemoveTicker(ReconnectHandle);
	if (WebSocket.IsValid())
	{
		WebSocket->OnConnected().Clear();
		WebSocket->OnConnectionError().Clear();
		WebSocket->OnClosed().Clear();
		WebSocket->OnMessage().Clear();
		WebSocket->Close();
	}
}

float FDabdabaNakamaSocket::BackoffSeconds(int32 Attempt)
{
	return FMath::Min(30.f, FMath::Pow(2.f, static_cast<float>(FMath::Clamp(Attempt, 0, 10))));
}

void FDabdabaNakamaSocket::SetState(EDabdabaSocketState NewState)
{
	if (State != NewState)
	{
		State = NewState;
		OnStateChanged.ExecuteIfBound(State);
	}
}

void FDabdabaNakamaSocket::Connect()
{
	bWantConnected = true;
	FTSTicker::GetCoreTicker().RemoveTicker(ReconnectHandle);
	ReconnectHandle.Reset();
	const FString Token = TokenProvider.IsBound() ? TokenProvider.Execute() : FString();
	if (Token.IsEmpty())
	{
		UE_LOG(LogDabdabaBackend, Warning, TEXT("Socket: no session token; will retry"));
		ScheduleReconnect();
		return;
	}
	if (WebSocket.IsValid())
	{
		WebSocket->OnConnected().Clear();
		WebSocket->OnConnectionError().Clear();
		WebSocket->OnClosed().Clear();
		WebSocket->OnMessage().Clear();
		WebSocket->Close();
		WebSocket.Reset();
	}
	IWebSocketsModule& Module = FModuleManager::LoadModuleChecked<IWebSocketsModule>(TEXT("WebSockets"));
	WebSocket = Module.CreateWebSocket(FDabdabaNakamaClient::MakeSocketUrl(BaseUrl, Token), FString());
	const TWeakPtr<FDabdabaNakamaSocket> Weak = AsShared();
	WebSocket->OnConnected().AddLambda([Weak]() { if (const TSharedPtr<FDabdabaNakamaSocket> Self = Weak.Pin()) { Self->HandleConnected(); } });
	WebSocket->OnConnectionError().AddLambda([Weak](const FString& Error) { if (const TSharedPtr<FDabdabaNakamaSocket> Self = Weak.Pin()) { Self->HandleConnectionError(Error); } });
	WebSocket->OnClosed().AddLambda([Weak](int32 Code, const FString& Reason, bool bClean) { if (const TSharedPtr<FDabdabaNakamaSocket> Self = Weak.Pin()) { Self->HandleClosed(Code, Reason, bClean); } });
	WebSocket->OnMessage().AddLambda([Weak](const FString& Message) { if (const TSharedPtr<FDabdabaNakamaSocket> Self = Weak.Pin()) { Self->HandleMessage(Message); } });
	SetState(ReconnectAttempt > 0 ? EDabdabaSocketState::Reconnecting : EDabdabaSocketState::Connecting);
	WebSocket->Connect();
}

void FDabdabaNakamaSocket::Disconnect()
{
	bWantConnected = false;
	FTSTicker::GetCoreTicker().RemoveTicker(ReconnectHandle);
	ReconnectHandle.Reset();
	JoinedRequests.Reset();
	ChannelIdsByTarget.Reset();
	PendingJoins.Reset();
	if (WebSocket.IsValid())
	{
		WebSocket->Close();
	}
	ReconnectAttempt = 0;
	SetState(EDabdabaSocketState::Disconnected);
}

void FDabdabaNakamaSocket::ScheduleReconnect()
{
	if (!bWantConnected || ReconnectHandle.IsValid())
	{
		return;
	}
	// Jitter spreads reconnects when a whole city server's players lose the backend at once.
	const float Delay = BackoffSeconds(ReconnectAttempt) * FMath::FRandRange(0.8f, 1.2f);
	++ReconnectAttempt;
	SetState(EDabdabaSocketState::Reconnecting);
	const TWeakPtr<FDabdabaNakamaSocket> Weak = AsShared();
	ReconnectHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak](float)
	{
		if (const TSharedPtr<FDabdabaNakamaSocket> Self = Weak.Pin())
		{
			Self->ReconnectHandle.Reset();
			if (Self->bWantConnected)
			{
				Self->Connect();
			}
		}
		return false;
	}), Delay);
	UE_LOG(LogDabdabaBackend, Log, TEXT("Socket: reconnecting in %.1f s (attempt %d)"), Delay, ReconnectAttempt);
}

void FDabdabaNakamaSocket::HandleConnected()
{
	ReconnectAttempt = 0;
	SetState(EDabdabaSocketState::Connected);
	// Rejoin channels the player was in before the drop.
	ChannelIdsByTarget.Reset();
	for (const TPair<FString, FChannelRequest>& Pair : JoinedRequests)
	{
		SendJoin(Pair.Value);
	}
}

void FDabdabaNakamaSocket::HandleConnectionError(const FString& Error)
{
	UE_LOG(LogDabdabaBackend, Warning, TEXT("Socket connection error: %s"), *Error);
	ScheduleReconnect();
}

void FDabdabaNakamaSocket::HandleClosed(int32 StatusCode, const FString& Reason, bool bWasClean)
{
	UE_LOG(LogDabdabaBackend, Log, TEXT("Socket closed (%d, %s, clean %d)"), StatusCode, *Reason, bWasClean ? 1 : 0);
	if (bWantConnected)
	{
		ScheduleReconnect();
	}
	else
	{
		SetState(EDabdabaSocketState::Disconnected);
	}
}

FString FDabdabaNakamaSocket::NextCid()
{
	return FString::FromInt(++CidCounter);
}

void FDabdabaNakamaSocket::SendEnvelope(const TSharedRef<FJsonObject>& Envelope)
{
	if (WebSocket.IsValid() && WebSocket->IsConnected())
	{
		WebSocket->Send(DabdabaBackendJson::Write(Envelope));
	}
}

void FDabdabaNakamaSocket::SendJoin(const FChannelRequest& Request)
{
	const FString Cid = NextCid();
	PendingJoins.Add(Cid, Request);
	const TSharedRef<FJsonObject> Join = MakeShared<FJsonObject>();
	Join->SetStringField(TEXT("target"), Request.Target);
	Join->SetNumberField(TEXT("type"), static_cast<int32>(Request.Type));
	Join->SetBoolField(TEXT("persistence"), Request.bPersistence);
	Join->SetBoolField(TEXT("hidden"), false);
	const TSharedRef<FJsonObject> Envelope = MakeShared<FJsonObject>();
	Envelope->SetStringField(TEXT("cid"), Cid);
	Envelope->SetObjectField(TEXT("channel_join"), Join);
	SendEnvelope(Envelope);
}

void FDabdabaNakamaSocket::JoinChannel(const FString& Target, EDabdabaChatChannelType Type, bool bPersistence)
{
	FChannelRequest Request;
	Request.Target = Target;
	Request.Type = Type;
	Request.bPersistence = bPersistence;
	JoinedRequests.Add(Target, Request);
	if (State == EDabdabaSocketState::Connected)
	{
		SendJoin(Request);
	}
}

void FDabdabaNakamaSocket::LeaveChannel(const FString& ChannelId)
{
	for (auto It = ChannelIdsByTarget.CreateIterator(); It; ++It)
	{
		if (It.Value() == ChannelId)
		{
			JoinedRequests.Remove(It.Key());
			It.RemoveCurrent();
		}
	}
	const TSharedRef<FJsonObject> Leave = MakeShared<FJsonObject>();
	Leave->SetStringField(TEXT("channel_id"), ChannelId);
	const TSharedRef<FJsonObject> Envelope = MakeShared<FJsonObject>();
	Envelope->SetStringField(TEXT("cid"), NextCid());
	Envelope->SetObjectField(TEXT("channel_leave"), Leave);
	SendEnvelope(Envelope);
}

bool FDabdabaNakamaSocket::SendChannelMessage(const FString& ChannelId, const TSharedRef<FJsonObject>& Content)
{
	if (State != EDabdabaSocketState::Connected || ChannelId.IsEmpty())
	{
		return false;
	}
	const TSharedRef<FJsonObject> Send = MakeShared<FJsonObject>();
	Send->SetStringField(TEXT("channel_id"), ChannelId);
	Send->SetStringField(TEXT("content"), DabdabaBackendJson::Write(Content));
	const TSharedRef<FJsonObject> Envelope = MakeShared<FJsonObject>();
	Envelope->SetStringField(TEXT("cid"), NextCid());
	Envelope->SetObjectField(TEXT("channel_message_send"), Send);
	SendEnvelope(Envelope);
	return true;
}

void FDabdabaNakamaSocket::HandleMessage(const FString& Message)
{
	const TSharedPtr<FJsonObject> Envelope = DabdabaBackendJson::ParseObject(Message);
	if (!Envelope.IsValid())
	{
		return;
	}
	const FString Cid = DabdabaBackendJson::GetString(*Envelope, TEXT("cid"));
	if (const TSharedPtr<FJsonObject> Channel = DabdabaBackendJson::GetObject(*Envelope, TEXT("channel")))
	{
		FChannelRequest Request;
		if (PendingJoins.RemoveAndCopyValue(Cid, Request))
		{
			const FString ChannelId = DabdabaBackendJson::GetString(*Channel, TEXT("id"));
			ChannelIdsByTarget.Add(Request.Target, ChannelId);
			OnChannelJoined.ExecuteIfBound(true, Request.Target, ChannelId);
		}
		return;
	}
	if (const TSharedPtr<FJsonObject> Error = DabdabaBackendJson::GetObject(*Envelope, TEXT("error")))
	{
		FChannelRequest Request;
		const FString Reason = DabdabaBackendJson::GetString(*Error, TEXT("message"), TEXT("socket_error"));
		if (PendingJoins.RemoveAndCopyValue(Cid, Request))
		{
			JoinedRequests.Remove(Request.Target);
			OnChannelJoined.ExecuteIfBound(false, Request.Target, Reason);
		}
		UE_LOG(LogDabdabaBackend, Warning, TEXT("Socket error (cid %s): %s"), *Cid, *Reason);
		return;
	}
	if (const TSharedPtr<FJsonObject> ChatMessage = DabdabaBackendJson::GetObject(*Envelope, TEXT("channel_message")))
	{
		FDabdabaChatMessage Parsed;
		if (DabdabaBackendJson::ParseChatMessage(*ChatMessage, Parsed))
		{
			OnChatMessage.ExecuteIfBound(Parsed);
		}
	}
}
