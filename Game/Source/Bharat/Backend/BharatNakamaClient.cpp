// Copyright [Working title]. All rights reserved.

#include "Backend/BharatNakamaClient.h"

#include "Backend/BharatBackendJson.h"
#include "HttpModule.h"
#include "IWebSocket.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/Base64.h"
#include "Modules/ModuleManager.h"
#include "WebSocketsModule.h"

FBharatNakamaClient::FBharatNakamaClient(const FBharatNakamaConfig& InConfig)
	: Config(InConfig)
{
	Config.BaseUrl.RemoveFromEnd(TEXT("/"));
}

FString FBharatNakamaClient::Url(const FString& Path) const
{
	return Config.BaseUrl + Path;
}

FString FBharatNakamaClient::BasicAuthHeader() const
{
	// Nakama authenticates with the server key as the Basic auth user name and an empty password.
	return TEXT("Basic ") + FBase64::Encode(Config.ServerKey + TEXT(":"));
}

FString FBharatNakamaClient::EncodeQuery(const FString& Value)
{
	return FGenericPlatformHttp::UrlEncode(Value);
}

FString FBharatNakamaClient::MakeSocketUrl(const FString& BaseUrl, const FString& Token)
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

void FBharatNakamaClient::AuthenticateDevice(const FString& DeviceId, bool bCreate, FBharatNakamaAuthComplete OnComplete)
{
	if (DeviceId.Len() < 10 || DeviceId.Len() > 128)
	{
		OnComplete.ExecuteIfBound(false, FBharatNakamaSession(), TEXT("bad_device_id"));
		return;
	}
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("id"), DeviceId);
	Authenticate(FString::Printf(TEXT("/v2/account/authenticate/device?create=%s"), bCreate ? TEXT("true") : TEXT("false")), BharatBackendJson::Write(Body), MoveTemp(OnComplete));
}

void FBharatNakamaClient::AuthenticateGoogle(const FString& Token, bool bCreate, FBharatNakamaAuthComplete OnComplete)
{
	if (Token.IsEmpty())
	{
		OnComplete.ExecuteIfBound(false, FBharatNakamaSession(), TEXT("no_google_token"));
		return;
	}
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("token"), Token);
	Authenticate(FString::Printf(TEXT("/v2/account/authenticate/google?create=%s"), bCreate ? TEXT("true") : TEXT("false")), BharatBackendJson::Write(Body), MoveTemp(OnComplete));
}

void FBharatNakamaClient::RefreshSession(const FString& RefreshToken, FBharatNakamaAuthComplete OnComplete)
{
	if (RefreshToken.IsEmpty())
	{
		OnComplete.ExecuteIfBound(false, FBharatNakamaSession(), TEXT("no_refresh_token"));
		return;
	}
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("token"), RefreshToken);
	Authenticate(TEXT("/v2/account/session/refresh"), BharatBackendJson::Write(Body), MoveTemp(OnComplete));
}

void FBharatNakamaClient::Authenticate(const FString& Path, const FString& BodyJson, FBharatNakamaAuthComplete OnComplete)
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
				OnComplete.ExecuteIfBound(false, FBharatNakamaSession(), TEXT("no_connection"));
				return;
			}
			if (Status < 200 || Status >= 300)
			{
				OnComplete.ExecuteIfBound(false, FBharatNakamaSession(), BharatBackendJson::ExtractErrorReason(Status, Body));
				return;
			}
			FBharatNakamaSession Session;
			const TSharedPtr<FJsonObject> Object = BharatBackendJson::ParseObject(Body);
			if (!Object.IsValid() || !FBharatNakamaSession::FromAuthResponse(*Object, Session))
			{
				OnComplete.ExecuteIfBound(false, FBharatNakamaSession(), TEXT("bad_session"));
				return;
			}
			OnComplete.ExecuteIfBound(true, Session, FString());
		});
	if (!Request->ProcessRequest())
	{
		UE_LOG(LogBharatBackend, Warning, TEXT("Could not start auth request to %s"), *Path);
	}
}

void FBharatNakamaClient::Logout(const FBharatNakamaSession& Session)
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
	Request->SetContentAsString(BharatBackendJson::Write(Body));
	Request->SetTimeout(Config.TimeoutSeconds);
	Request->ProcessRequest();
}

void FBharatNakamaClient::CallRpc(const FString& RpcId, const FString& PayloadJson, const FString& BearerToken, FBharatRpcComplete OnComplete)
{
	if (BearerToken.IsEmpty())
	{
		FBharatRpcResult Result;
		Result.Reason = TEXT("unauthenticated");
		OnComplete.ExecuteIfBound(Result);
		return;
	}
	SendRpc(Url(FString::Printf(TEXT("/v2/rpc/%s?unwrap"), *EncodeQuery(RpcId))), PayloadJson, TEXT("Bearer ") + BearerToken, MoveTemp(OnComplete));
}

void FBharatNakamaClient::CallServerRpc(const FString& RpcId, const FString& PayloadJson, const FString& HttpKey, FBharatRpcComplete OnComplete)
{
	if (HttpKey.IsEmpty())
	{
		FBharatRpcResult Result;
		Result.Reason = TEXT("no_http_key");
		OnComplete.ExecuteIfBound(Result);
		return;
	}
	// No Authorization header: server RPCs must not carry a user session (D-006).
	SendRpc(Url(FString::Printf(TEXT("/v2/rpc/%s?unwrap&http_key=%s"), *EncodeQuery(RpcId), *EncodeQuery(HttpKey))), PayloadJson, FString(), MoveTemp(OnComplete));
}

void FBharatNakamaClient::SendRpc(const FString& RequestUrl, const FString& PayloadJson, const FString& AuthorizationHeader, FBharatRpcComplete OnComplete)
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
			OnComplete.ExecuteIfBound(BharatBackendJson::ParseRpcResponse(bConnected, Status, Body));
		});
	if (!Request->ProcessRequest())
	{
		FBharatRpcResult Result;
		Result.Reason = TEXT("no_connection");
		OnComplete.ExecuteIfBound(Result);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Realtime socket

FBharatNakamaSocket::FBharatNakamaSocket(const FString& InBaseUrl, FBharatSocketTokenProvider InTokenProvider)
	: BaseUrl(InBaseUrl)
	, TokenProvider(MoveTemp(InTokenProvider))
{
}

FBharatNakamaSocket::~FBharatNakamaSocket()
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

float FBharatNakamaSocket::BackoffSeconds(int32 Attempt)
{
	return FMath::Min(30.f, FMath::Pow(2.f, static_cast<float>(FMath::Clamp(Attempt, 0, 10))));
}

void FBharatNakamaSocket::SetState(EBharatSocketState NewState)
{
	if (State != NewState)
	{
		State = NewState;
		OnStateChanged.ExecuteIfBound(State);
	}
}

void FBharatNakamaSocket::Connect()
{
	bWantConnected = true;
	FTSTicker::GetCoreTicker().RemoveTicker(ReconnectHandle);
	ReconnectHandle.Reset();
	const FString Token = TokenProvider.IsBound() ? TokenProvider.Execute() : FString();
	if (Token.IsEmpty())
	{
		UE_LOG(LogBharatBackend, Warning, TEXT("Socket: no session token; will retry"));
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
	WebSocket = Module.CreateWebSocket(FBharatNakamaClient::MakeSocketUrl(BaseUrl, Token), FString());
	const TWeakPtr<FBharatNakamaSocket> Weak = AsShared();
	WebSocket->OnConnected().AddLambda([Weak]() { if (const TSharedPtr<FBharatNakamaSocket> Self = Weak.Pin()) { Self->HandleConnected(); } });
	WebSocket->OnConnectionError().AddLambda([Weak](const FString& Error) { if (const TSharedPtr<FBharatNakamaSocket> Self = Weak.Pin()) { Self->HandleConnectionError(Error); } });
	WebSocket->OnClosed().AddLambda([Weak](int32 Code, const FString& Reason, bool bClean) { if (const TSharedPtr<FBharatNakamaSocket> Self = Weak.Pin()) { Self->HandleClosed(Code, Reason, bClean); } });
	WebSocket->OnMessage().AddLambda([Weak](const FString& Message) { if (const TSharedPtr<FBharatNakamaSocket> Self = Weak.Pin()) { Self->HandleMessage(Message); } });
	SetState(ReconnectAttempt > 0 ? EBharatSocketState::Reconnecting : EBharatSocketState::Connecting);
	WebSocket->Connect();
}

void FBharatNakamaSocket::Disconnect()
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
	SetState(EBharatSocketState::Disconnected);
}

void FBharatNakamaSocket::ScheduleReconnect()
{
	if (!bWantConnected || ReconnectHandle.IsValid())
	{
		return;
	}
	// Jitter spreads reconnects when a whole city server's players lose the backend at once.
	const float Delay = BackoffSeconds(ReconnectAttempt) * FMath::FRandRange(0.8f, 1.2f);
	++ReconnectAttempt;
	SetState(EBharatSocketState::Reconnecting);
	const TWeakPtr<FBharatNakamaSocket> Weak = AsShared();
	ReconnectHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak](float)
	{
		if (const TSharedPtr<FBharatNakamaSocket> Self = Weak.Pin())
		{
			Self->ReconnectHandle.Reset();
			if (Self->bWantConnected)
			{
				Self->Connect();
			}
		}
		return false;
	}), Delay);
	UE_LOG(LogBharatBackend, Log, TEXT("Socket: reconnecting in %.1f s (attempt %d)"), Delay, ReconnectAttempt);
}

void FBharatNakamaSocket::HandleConnected()
{
	ReconnectAttempt = 0;
	SetState(EBharatSocketState::Connected);
	// Rejoin channels the player was in before the drop.
	ChannelIdsByTarget.Reset();
	for (const TPair<FString, FChannelRequest>& Pair : JoinedRequests)
	{
		SendJoin(Pair.Value);
	}
}

void FBharatNakamaSocket::HandleConnectionError(const FString& Error)
{
	UE_LOG(LogBharatBackend, Warning, TEXT("Socket connection error: %s"), *Error);
	ScheduleReconnect();
}

void FBharatNakamaSocket::HandleClosed(int32 StatusCode, const FString& Reason, bool bWasClean)
{
	UE_LOG(LogBharatBackend, Log, TEXT("Socket closed (%d, %s, clean %d)"), StatusCode, *Reason, bWasClean ? 1 : 0);
	if (bWantConnected)
	{
		ScheduleReconnect();
	}
	else
	{
		SetState(EBharatSocketState::Disconnected);
	}
}

FString FBharatNakamaSocket::NextCid()
{
	return FString::FromInt(++CidCounter);
}

void FBharatNakamaSocket::SendEnvelope(const TSharedRef<FJsonObject>& Envelope)
{
	if (WebSocket.IsValid() && WebSocket->IsConnected())
	{
		WebSocket->Send(BharatBackendJson::Write(Envelope));
	}
}

void FBharatNakamaSocket::SendJoin(const FChannelRequest& Request)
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

void FBharatNakamaSocket::JoinChannel(const FString& Target, EBharatChatChannelType Type, bool bPersistence)
{
	FChannelRequest Request;
	Request.Target = Target;
	Request.Type = Type;
	Request.bPersistence = bPersistence;
	JoinedRequests.Add(Target, Request);
	if (State == EBharatSocketState::Connected)
	{
		SendJoin(Request);
	}
}

void FBharatNakamaSocket::LeaveChannel(const FString& ChannelId)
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

bool FBharatNakamaSocket::SendChannelMessage(const FString& ChannelId, const TSharedRef<FJsonObject>& Content)
{
	if (State != EBharatSocketState::Connected || ChannelId.IsEmpty())
	{
		return false;
	}
	const TSharedRef<FJsonObject> Send = MakeShared<FJsonObject>();
	Send->SetStringField(TEXT("channel_id"), ChannelId);
	Send->SetStringField(TEXT("content"), BharatBackendJson::Write(Content));
	const TSharedRef<FJsonObject> Envelope = MakeShared<FJsonObject>();
	Envelope->SetStringField(TEXT("cid"), NextCid());
	Envelope->SetObjectField(TEXT("channel_message_send"), Send);
	SendEnvelope(Envelope);
	return true;
}

void FBharatNakamaSocket::HandleMessage(const FString& Message)
{
	const TSharedPtr<FJsonObject> Envelope = BharatBackendJson::ParseObject(Message);
	if (!Envelope.IsValid())
	{
		return;
	}
	const FString Cid = BharatBackendJson::GetString(*Envelope, TEXT("cid"));
	if (const TSharedPtr<FJsonObject> Channel = BharatBackendJson::GetObject(*Envelope, TEXT("channel")))
	{
		FChannelRequest Request;
		if (PendingJoins.RemoveAndCopyValue(Cid, Request))
		{
			const FString ChannelId = BharatBackendJson::GetString(*Channel, TEXT("id"));
			ChannelIdsByTarget.Add(Request.Target, ChannelId);
			OnChannelJoined.ExecuteIfBound(true, Request.Target, ChannelId);
		}
		return;
	}
	if (const TSharedPtr<FJsonObject> Error = BharatBackendJson::GetObject(*Envelope, TEXT("error")))
	{
		FChannelRequest Request;
		const FString Reason = BharatBackendJson::GetString(*Error, TEXT("message"), TEXT("socket_error"));
		if (PendingJoins.RemoveAndCopyValue(Cid, Request))
		{
			JoinedRequests.Remove(Request.Target);
			OnChannelJoined.ExecuteIfBound(false, Request.Target, Reason);
		}
		UE_LOG(LogBharatBackend, Warning, TEXT("Socket error (cid %s): %s"), *Cid, *Reason);
		return;
	}
	if (const TSharedPtr<FJsonObject> ChatMessage = BharatBackendJson::GetObject(*Envelope, TEXT("channel_message")))
	{
		FBharatChatMessage Parsed;
		if (BharatBackendJson::ParseChatMessage(*ChatMessage, Parsed))
		{
			OnChatMessage.ExecuteIfBound(Parsed);
		}
	}
}
