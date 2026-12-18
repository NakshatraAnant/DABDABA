// Copyright [Working title]. All rights reserved.

#include "Backend/BharatBackendSubsystem.h"

#include "Backend/BharatBackendJson.h"
#include "Backend/BharatNakamaClient.h"
#include "Core/BharatSettings.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/DateTime.h"
#include "Misc/Guid.h"
#include "OnlineSubsystem.h"

namespace
{
	const TCHAR* const SaveSlot = TEXT("BharatBackend");
	const FName GooglePlaySubsystem(TEXT("GOOGLEPLAY"));
}

bool UBharatBackendSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Players sign in; dedicated servers use UBharatServerBackendSubsystem with the http key instead.
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UBharatBackendSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const UBharatSettings* Settings = UBharatSettings::Get();
	FBharatNakamaConfig Config;
	Config.BaseUrl = Settings->ResolveNakamaUrl();
	const FString KeyFromEnv = FPlatformMisc::GetEnvironmentVariable(TEXT("BHARAT_NAKAMA_SERVER_KEY"));
	Config.ServerKey = KeyFromEnv.IsEmpty() ? Settings->NakamaServerKey : KeyFromEnv;
	Config.TimeoutSeconds = Settings->RequestTimeoutSeconds;
	Client = MakeShared<FBharatNakamaClient>(Config);
	LoadSave();
	UE_LOG(LogBharatBackend, Log, TEXT("Backend client ready for %s"), *Config.BaseUrl);
}

void UBharatBackendSubsystem::Deinitialize()
{
	if (Socket.IsValid())
	{
		Socket->Disconnect();
		Socket.Reset();
	}
	if (GoogleLoginHandle.IsValid())
	{
		if (IOnlineSubsystem* Oss = IOnlineSubsystem::Get(GooglePlaySubsystem))
		{
			if (const IOnlineIdentityPtr Identity = Oss->GetIdentityInterface())
			{
				Identity->ClearOnLoginCompleteDelegate_Handle(0, GoogleLoginHandle);
			}
		}
	}
	Client.Reset();
	Super::Deinitialize();
}

int64 UBharatBackendSubsystem::NowUnix() const
{
	return FDateTime::UtcNow().ToUnixTimestamp();
}

bool UBharatBackendSubsystem::IsSignedIn() const
{
	return Session.IsValid(NowUnix()) || Session.CanRefresh(NowUnix());
}

void UBharatBackendSubsystem::LoadSave()
{
	SaveData = Cast<UBharatBackendSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlot, 0));
	if (!SaveData)
	{
		SaveData = Cast<UBharatBackendSaveGame>(UGameplayStatics::CreateSaveGameObject(UBharatBackendSaveGame::StaticClass()));
	}
	if (SaveData && SaveData->InstallId.IsEmpty())
	{
		// A random id per install: no hardware identifier is collected (CLAUDE.md, DPDP data inventory).
		SaveData->InstallId = TEXT("bharat-") + FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
		PersistSave();
	}
}

void UBharatBackendSubsystem::PersistSave()
{
	if (SaveData && !UGameplayStatics::SaveGameToSlot(SaveData, SaveSlot, 0))
	{
		UE_LOG(LogBharatBackend, Warning, TEXT("Could not write the backend save slot"));
	}
}

void UBharatBackendSubsystem::SetLoginState(EBharatLoginState NewState, const FString& Reason)
{
	if (NewState == EBharatLoginState::Failed)
	{
		LastLoginError = Reason;
	}
	if (LoginState != NewState || NewState == EBharatLoginState::Failed)
	{
		LoginState = NewState;
		UE_LOG(LogBharatBackend, Log, TEXT("Login state %s %s"), *UEnum::GetValueAsString(NewState), *Reason);
		OnLoginStateChanged.Broadcast(NewState, Reason);
	}
}

void UBharatBackendSubsystem::SetSession(const FBharatNakamaSession& NewSession)
{
	const bool bWasSignedIn = !Session.Token.IsEmpty();
	Session = NewSession;
	if (SaveData)
	{
		SaveData->RefreshToken = Session.RefreshToken;
		SaveData->AuthMethod = AuthMethod;
		PersistSave();
	}
	if (!bWasSignedIn)
	{
		OnSessionChanged.Broadcast(true);
	}
}

void UBharatBackendSubsystem::ClearSession()
{
	const bool bWasSignedIn = !Session.Token.IsEmpty();
	Session = FBharatNakamaSession();
	Profile = FBharatAccountProfile();
	if (SaveData)
	{
		SaveData->RefreshToken.Reset();
		SaveData->AuthMethod.Reset();
		PersistSave();
	}
	if (bWasSignedIn)
	{
		OnSessionChanged.Broadcast(false);
	}
}

void UBharatBackendSubsystem::StartGuestLogin()
{
	if (!Client.IsValid() || !SaveData)
	{
		SetLoginState(EBharatLoginState::Failed, TEXT("backend_not_ready"));
		return;
	}
	SetLoginState(EBharatLoginState::Authenticating);
	AuthMethod = TEXT("device");
	TWeakObjectPtr<UBharatBackendSubsystem> WeakThis(this);
	Client->AuthenticateDevice(SaveData->InstallId, /*bCreate*/ true, FBharatNakamaAuthComplete::CreateLambda(
		[WeakThis](bool bOk, const FBharatNakamaSession& NewSession, const FString& Reason)
		{
			if (UBharatBackendSubsystem* Self = WeakThis.Get())
			{
				Self->HandleAuthenticated(bOk, NewSession, Reason, TEXT("device"));
			}
		}));
}

void UBharatBackendSubsystem::StartGoogleLogin()
{
	IOnlineSubsystem* Oss = IOnlineSubsystem::Get(GooglePlaySubsystem);
	const IOnlineIdentityPtr Identity = Oss ? Oss->GetIdentityInterface() : nullptr;
	if (!Identity.IsValid() || !Client.IsValid())
	{
		// Desktop and editor builds have no Google Play Games; the UI offers guest sign-in instead.
		SetLoginState(EBharatLoginState::Failed, TEXT("google_play_unavailable"));
		return;
	}
	SetLoginState(EBharatLoginState::Authenticating);
	AuthMethod = TEXT("google");
	if (GoogleLoginHandle.IsValid())
	{
		Identity->ClearOnLoginCompleteDelegate_Handle(0, GoogleLoginHandle);
	}
	TWeakObjectPtr<UBharatBackendSubsystem> WeakThis(this);
	GoogleLoginHandle = Identity->AddOnLoginCompleteDelegate_Handle(0, FOnLoginCompleteDelegate::CreateLambda(
		[WeakThis](int32 LocalUserNum, bool bWasSuccessful, const FUniqueNetId&, const FString& Error)
		{
			UBharatBackendSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			IOnlineSubsystem* Subsystem = IOnlineSubsystem::Get(GooglePlaySubsystem);
			const IOnlineIdentityPtr Ident = Subsystem ? Subsystem->GetIdentityInterface() : nullptr;
			if (Ident.IsValid())
			{
				Ident->ClearOnLoginCompleteDelegate_Handle(LocalUserNum, Self->GoogleLoginHandle);
			}
			Self->GoogleLoginHandle.Reset();
			if (!bWasSuccessful || !Ident.IsValid())
			{
				Self->SetLoginState(EBharatLoginState::Failed, Error.IsEmpty() ? TEXT("google_sign_in_failed") : Error);
				return;
			}
			// With a server client id configured, the Google Play identity's auth token is the server auth code
			// that Nakama exchanges with Google (MANUAL steps in docs/manual/WS-D.md).
			const FString ServerAuthCode = Ident->GetAuthToken(LocalUserNum);
			Self->Client->AuthenticateGoogle(ServerAuthCode, /*bCreate*/ true, FBharatNakamaAuthComplete::CreateLambda(
				[WeakThis](bool bOk, const FBharatNakamaSession& NewSession, const FString& Reason)
				{
					if (UBharatBackendSubsystem* Inner = WeakThis.Get())
					{
						Inner->HandleAuthenticated(bOk, NewSession, Reason, TEXT("google"));
					}
				}));
		}));
	if (!Identity->Login(0, FOnlineAccountCredentials()))
	{
		Identity->ClearOnLoginCompleteDelegate_Handle(0, GoogleLoginHandle);
		GoogleLoginHandle.Reset();
		SetLoginState(EBharatLoginState::Failed, TEXT("google_sign_in_failed"));
	}
}

void UBharatBackendSubsystem::TryResumeSession()
{
	if (!Client.IsValid() || !SaveData || SaveData->RefreshToken.IsEmpty())
	{
		SetLoginState(EBharatLoginState::SignedOut);
		return;
	}
	SetLoginState(EBharatLoginState::Authenticating);
	AuthMethod = SaveData->AuthMethod;
	TWeakObjectPtr<UBharatBackendSubsystem> WeakThis(this);
	Client->RefreshSession(SaveData->RefreshToken, FBharatNakamaAuthComplete::CreateLambda(
		[WeakThis](bool bOk, const FBharatNakamaSession& NewSession, const FString& Reason)
		{
			UBharatBackendSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (!bOk && Reason != TEXT("no_connection"))
			{
				// Expired or revoked: forget it so the title screen offers sign-in again.
				Self->ClearSession();
				Self->SetLoginState(EBharatLoginState::SignedOut, Reason);
				return;
			}
			Self->HandleAuthenticated(bOk, NewSession, Reason, Self->AuthMethod);
		}));
}

void UBharatBackendSubsystem::HandleAuthenticated(bool bOk, const FBharatNakamaSession& NewSession, const FString& Reason, const FString& Method)
{
	if (!bOk)
	{
		SetLoginState(EBharatLoginState::Failed, Reason);
		return;
	}
	AuthMethod = Method;
	SetSession(NewSession);
	FetchProfileAfterAuth();
}

bool UBharatBackendSubsystem::IsMissingProfileReason(const FString& Reason)
{
	return Reason == TEXT("profile_missing");
}

void UBharatBackendSubsystem::FetchProfileAfterAuth()
{
	TWeakObjectPtr<UBharatBackendSubsystem> WeakThis(this);
	CallRpc(TEXT("account_get_profile"), MakeShared<FJsonObject>(), FBharatRpcComplete::CreateLambda([WeakThis](const FBharatRpcResult& Result)
	{
		UBharatBackendSubsystem* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		FBharatAccountProfile Parsed;
		const bool bParsed = Result.bOk && Result.Payload.IsValid() && BharatBackendJson::ParseAccountProfile(*Result.Payload, Parsed);
		if (bParsed && Parsed.HasAgeDeclaration())
		{
			Self->Profile = Parsed;
			Self->OnProfileChanged.Broadcast(Self->Profile);
			Self->SetLoginState(EBharatLoginState::Ready);
			Self->ConnectRealtime();
			return;
		}
		if ((Result.bOk && (!bParsed || !Parsed.HasAgeDeclaration())) || IsMissingProfileReason(Result.Reason))
		{
			Self->SetLoginState(EBharatLoginState::NeedsAgeGate);
			return;
		}
		Self->SetLoginState(EBharatLoginState::Failed, Result.Reason);
	}));
}

bool UBharatBackendSubsystem::SubmitAgeGate(int32 BirthYear)
{
	const int32 ThisYear = FDateTime::UtcNow().GetYear();
	if (LoginState != EBharatLoginState::NeedsAgeGate || BirthYear < 1900 || BirthYear > ThisYear)
	{
		return false;
	}
	PendingBirthYear = BirthYear;
	SetLoginState(EBharatLoginState::NeedsConsent);
	return true;
}

void UBharatBackendSubsystem::SubmitConsent(const FString& ConsentVersion, bool bAnalytics, bool bCrashReports, bool bPersonalisedAds)
{
	if (LoginState != EBharatLoginState::NeedsConsent || PendingBirthYear <= 0 || ConsentVersion.IsEmpty())
	{
		return;
	}
	SetLoginState(EBharatLoginState::Bootstrapping);
	const TSharedRef<FJsonObject> Consents = MakeShared<FJsonObject>();
	Consents->SetBoolField(TEXT("analytics"), bAnalytics);
	Consents->SetBoolField(TEXT("crash_reports"), bCrashReports);
	Consents->SetBoolField(TEXT("personalised_ads"), bPersonalisedAds);
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetNumberField(TEXT("birth_year"), PendingBirthYear);
	Payload->SetStringField(TEXT("consent_version"), ConsentVersion);
	Payload->SetObjectField(TEXT("consents"), Consents);
	TWeakObjectPtr<UBharatBackendSubsystem> WeakThis(this);
	CallRpc(TEXT("account_bootstrap"), Payload, FBharatRpcComplete::CreateLambda([WeakThis](const FBharatRpcResult& Result)
	{
		UBharatBackendSubsystem* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		FBharatAccountProfile Parsed;
		if (!Result.bOk || !Result.Payload.IsValid() || !BharatBackendJson::ParseAccountProfile(*Result.Payload, Parsed))
		{
			// Back to the consent screen with the reason, so the player can retry without retyping the age.
			Self->SetLoginState(EBharatLoginState::Failed, Result.Reason.IsEmpty() ? TEXT("bootstrap_failed") : Result.Reason);
			Self->SetLoginState(EBharatLoginState::NeedsConsent, Result.Reason);
			return;
		}
		Self->PendingBirthYear = 0;
		Self->Profile = Parsed;
		Self->OnProfileChanged.Broadcast(Self->Profile);
		Self->SetLoginState(EBharatLoginState::Ready);
		Self->ConnectRealtime();
	}));
}

void UBharatBackendSubsystem::SignOut()
{
	if (Socket.IsValid())
	{
		Socket->Disconnect();
		Socket.Reset();
	}
	if (Client.IsValid())
	{
		Client->Logout(Session);
	}
	ClearSession();
	PendingBirthYear = 0;
	SetLoginState(EBharatLoginState::SignedOut);
}

void UBharatBackendSubsystem::RefreshProfile()
{
	TWeakObjectPtr<UBharatBackendSubsystem> WeakThis(this);
	CallRpc(TEXT("account_get_profile"), MakeShared<FJsonObject>(), FBharatRpcComplete::CreateLambda([WeakThis](const FBharatRpcResult& Result)
	{
		UBharatBackendSubsystem* Self = WeakThis.Get();
		FBharatAccountProfile Parsed;
		if (Self && Result.bOk && Result.Payload.IsValid() && BharatBackendJson::ParseAccountProfile(*Result.Payload, Parsed))
		{
			Self->Profile = Parsed;
			Self->OnProfileChanged.Broadcast(Self->Profile);
		}
	}));
}

void UBharatBackendSubsystem::EnsureFreshSession(TFunction<void(bool)> Then)
{
	const int64 Now = NowUnix();
	if (!Session.NeedsRefresh(Now, RefreshMarginSeconds))
	{
		Then(true);
		return;
	}
	if (!Session.CanRefresh(Now) || !Client.IsValid())
	{
		Then(false);
		return;
	}
	// One refresh for every caller that arrives while it is in flight.
	RefreshWaiters.Add(MoveTemp(Then));
	if (bRefreshInFlight)
	{
		return;
	}
	bRefreshInFlight = true;
	TWeakObjectPtr<UBharatBackendSubsystem> WeakThis(this);
	Client->RefreshSession(Session.RefreshToken, FBharatNakamaAuthComplete::CreateLambda(
		[WeakThis](bool bOk, const FBharatNakamaSession& NewSession, const FString& Reason)
		{
			UBharatBackendSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			Self->bRefreshInFlight = false;
			if (bOk)
			{
				Self->SetSession(NewSession);
			}
			else
			{
				UE_LOG(LogBharatBackend, Warning, TEXT("Session refresh failed: %s"), *Reason);
			}
			TArray<TFunction<void(bool)>> Waiters = MoveTemp(Self->RefreshWaiters);
			for (TFunction<void(bool)>& Waiter : Waiters)
			{
				Waiter(bOk);
			}
		}));
}

void UBharatBackendSubsystem::CallRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, FBharatRpcComplete OnComplete)
{
	FQueuedRpc Call;
	Call.RpcId = RpcId;
	Call.PayloadJson = BharatBackendJson::Write(Payload);
	Call.OnComplete = MoveTemp(OnComplete);
	SendQueued(MoveTemp(Call));
}

void UBharatBackendSubsystem::SendQueued(FQueuedRpc&& InCall)
{
	if (InCall.RpcId.StartsWith(TEXT("srv_")))
	{
		// Server RPCs reject user sessions anyway; refusing here keeps the mistake out of the logs of the backend.
		FBharatRpcResult Result;
		Result.Reason = TEXT("server_rpc_from_client");
		InCall.OnComplete.ExecuteIfBound(Result);
		return;
	}
	TSharedRef<FQueuedRpc> Call = MakeShared<FQueuedRpc>(MoveTemp(InCall));
	TWeakObjectPtr<UBharatBackendSubsystem> WeakThis(this);
	EnsureFreshSession([WeakThis, Call](bool bFresh)
	{
		UBharatBackendSubsystem* Self = WeakThis.Get();
		if (!Self || !Self->Client.IsValid())
		{
			return;
		}
		if (!bFresh)
		{
			FBharatRpcResult Result;
			Result.Reason = TEXT("unauthenticated");
			Result.HttpStatus = 401;
			Call->OnComplete.ExecuteIfBound(Result);
			return;
		}
		Self->Client->CallRpc(Call->RpcId, Call->PayloadJson, Self->Session.Token, FBharatRpcComplete::CreateLambda([WeakThis, Call](const FBharatRpcResult& Result)
		{
			UBharatBackendSubsystem* Inner = WeakThis.Get();
			if (Inner && Result.HttpStatus == 401 && !Call->bRetriedAfterRefresh && Inner->Session.CanRefresh(Inner->NowUnix()))
			{
				// The token was revoked or the clocks disagree: force one refresh and retry once.
				Call->bRetriedAfterRefresh = true;
				Inner->Session.ExpiresAtUnix = 0;
				Inner->SendQueued(MoveTemp(*Call));
				return;
			}
			Call->OnComplete.ExecuteIfBound(Result);
		}));
	});
}

void UBharatBackendSubsystem::CallRpcJson(const FString& RpcId, const FString& PayloadJson, const FBharatRpcCompleteDynamic& OnComplete)
{
	TSharedPtr<FJsonObject> Payload = BharatBackendJson::ParseObject(PayloadJson.IsEmpty() ? TEXT("{}") : PayloadJson);
	if (!Payload.IsValid())
	{
		FBharatRpcResultBP Bad;
		Bad.Reason = TEXT("bad_payload");
		OnComplete.ExecuteIfBound(Bad);
		return;
	}
	CallRpc(RpcId, Payload.ToSharedRef(), FBharatRpcComplete::CreateLambda([OnComplete](const FBharatRpcResult& Result)
	{
		OnComplete.ExecuteIfBound(FBharatRpcResultBP::FromResult(Result));
	}));
}

void UBharatBackendSubsystem::ListCharacters()
{
	TWeakObjectPtr<UBharatBackendSubsystem> WeakThis(this);
	CallRpc(TEXT("character_list"), MakeShared<FJsonObject>(), FBharatRpcComplete::CreateLambda([WeakThis](const FBharatRpcResult& Result)
	{
		if (UBharatBackendSubsystem* Self = WeakThis.Get())
		{
			const TArray<FBharatCharacterSummary> Characters = Result.bOk && Result.Payload.IsValid() ? BharatBackendJson::ParseCharacterList(*Result.Payload) : TArray<FBharatCharacterSummary>();
			Self->OnCharactersListed.Broadcast(Result.bOk, Characters);
		}
	}));
}

bool UBharatBackendSubsystem::RequestPermanentDeath(const FString& CharacterId, const FString& CharacterName, const FString& TypedConfirmation, FBharatRpcCompleteDynamic OnComplete)
{
	// The typed name must match exactly (case and spaces trimmed only): an accidental tap must never end a character.
	if (CharacterId.IsEmpty() || CharacterName.IsEmpty() || !TypedConfirmation.TrimStartAndEnd().Equals(CharacterName.TrimStartAndEnd(), ESearchCase::CaseSensitive))
	{
		return false;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	Payload->SetBoolField(TEXT("permanent_death"), true);
	CallRpc(TEXT("character_delete"), Payload, FBharatRpcComplete::CreateLambda([OnComplete](const FBharatRpcResult& Result)
	{
		OnComplete.ExecuteIfBound(FBharatRpcResultBP::FromResult(Result));
	}));
	return true;
}

void UBharatBackendSubsystem::ConnectRealtime()
{
	if (!Client.IsValid())
	{
		return;
	}
	if (!Socket.IsValid())
	{
		TWeakObjectPtr<UBharatBackendSubsystem> WeakThis(this);
		Socket = MakeShared<FBharatNakamaSocket>(Client->GetConfig().BaseUrl, FBharatSocketTokenProvider::CreateLambda([WeakThis]()
		{
			// Refresh ahead of a reconnect when the token is close to expiry; the next attempt picks up the new one.
			UBharatBackendSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return FString();
			}
			if (Self->Session.NeedsRefresh(Self->NowUnix(), RefreshMarginSeconds))
			{
				Self->EnsureFreshSession([](bool) {});
				return Self->Session.IsValid(Self->NowUnix()) ? Self->Session.Token : FString();
			}
			return Self->Session.Token;
		}));
		Socket->OnStateChanged.BindLambda([WeakThis](EBharatSocketState State)
		{
			if (UBharatBackendSubsystem* Self = WeakThis.Get())
			{
				Self->OnSocketStateChanged.Broadcast(State);
			}
		});
		Socket->OnChatMessage.BindLambda([WeakThis](const FBharatChatMessage& Message)
		{
			if (UBharatBackendSubsystem* Self = WeakThis.Get())
			{
				Self->OnChatMessage.Broadcast(Message);
			}
		});
		Socket->OnChannelJoined.BindLambda([WeakThis](bool bOk, const FString& Target, const FString& ChannelIdOrReason)
		{
			if (UBharatBackendSubsystem* Self = WeakThis.Get())
			{
				Self->OnChannelJoined.Broadcast(bOk, Target, ChannelIdOrReason);
			}
		});
	}
	if (Socket->GetState() == EBharatSocketState::Disconnected)
	{
		Socket->Connect();
	}
}

void UBharatBackendSubsystem::JoinChatChannel(const FString& Target, EBharatChatChannelType Type, bool bPersistence)
{
	ConnectRealtime();
	if (Socket.IsValid() && !Target.IsEmpty())
	{
		Socket->JoinChannel(Target, Type, bPersistence);
	}
}

void UBharatBackendSubsystem::LeaveChatChannel(const FString& ChannelId)
{
	if (Socket.IsValid())
	{
		Socket->LeaveChannel(ChannelId);
	}
}

bool UBharatBackendSubsystem::SendChatMessage(const FString& ChannelId, const FString& Text)
{
	if (!Socket.IsValid() || Text.TrimStartAndEnd().IsEmpty())
	{
		return false;
	}
	const TSharedRef<FJsonObject> Content = MakeShared<FJsonObject>();
	Content->SetStringField(TEXT("text"), Text.Left(500));
	return Socket->SendChannelMessage(ChannelId, Content);
}

EBharatSocketState UBharatBackendSubsystem::GetSocketState() const
{
	return Socket.IsValid() ? Socket->GetState() : EBharatSocketState::Disconnected;
}

#if BHARAT_WITH_DEBUG_COMMANDS
namespace
{
	UBharatBackendSubsystem* FindBackend(UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UBharatBackendSubsystem>() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs GBackendStatus(TEXT("Bharat.Backend.Status"), TEXT("Prints the login state, user id and socket state."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (const UBharatBackendSubsystem* Backend = FindBackend(World))
			{
				UE_LOG(LogBharatBackend, Display, TEXT("Login %s, user %s, token expires %lld, socket %s, last error '%s'"),
					*UEnum::GetValueAsString(Backend->GetLoginState()), *Backend->GetSession().UserId, Backend->GetSession().ExpiresAtUnix,
					*UEnum::GetValueAsString(Backend->GetSocketState()), *Backend->GetLastLoginError());
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GBackendGuest(TEXT("Bharat.Backend.LoginGuest"), TEXT("Signs in as a guest with this install's id."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (UBharatBackendSubsystem* Backend = FindBackend(World))
			{
				Backend->StartGuestLogin();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GBackendRpc(TEXT("Bharat.Backend.Rpc"), TEXT("Bharat.Backend.Rpc <rpc_id> [json]: calls a client RPC and logs the result."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UBharatBackendSubsystem* Backend = FindBackend(World);
			if (!Backend || Args.Num() < 1)
			{
				return;
			}
			FString Json = TEXT("{}");
			if (Args.Num() > 1)
			{
				Json = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
			}
			const TSharedPtr<FJsonObject> Payload = BharatBackendJson::ParseObject(Json);
			if (!Payload.IsValid())
			{
				UE_LOG(LogBharatBackend, Error, TEXT("Payload is not a JSON object"));
				return;
			}
			const FString RpcId = Args[0];
			Backend->CallRpc(RpcId, Payload.ToSharedRef(), FBharatRpcComplete::CreateLambda([RpcId](const FBharatRpcResult& Result)
			{
				UE_LOG(LogBharatBackend, Display, TEXT("%s -> ok %d, http %d, reason '%s', payload %s"), *RpcId, Result.bOk ? 1 : 0, Result.HttpStatus, *Result.Reason,
					Result.Payload.IsValid() ? *BharatBackendJson::Write(Result.Payload.ToSharedRef()) : TEXT("null"));
			}));
		}));

	FAutoConsoleCommandWithWorldAndArgs GBackendChat(TEXT("Bharat.Backend.Chat"), TEXT("Bharat.Backend.Chat <channel_id> <text>: sends a chat message."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UBharatBackendSubsystem* Backend = FindBackend(World);
			if (Backend && Args.Num() >= 2)
			{
				const bool bSent = Backend->SendChatMessage(Args[0], FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")));
				UE_LOG(LogBharatBackend, Display, TEXT("Chat sent: %d"), bSent ? 1 : 0);
			}
		}));
}
#endif // BHARAT_WITH_DEBUG_COMMANDS
