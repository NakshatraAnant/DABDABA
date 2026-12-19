// Copyright DABDABA. All rights reserved.

#include "Backend/DabdabaBackendSubsystem.h"

#include "Backend/DabdabaBackendJson.h"
#include "Backend/DabdabaNakamaClient.h"
#include "Core/DabdabaSettings.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/DateTime.h"
#include "Misc/Guid.h"
#include "OnlineSubsystem.h"

namespace
{
	const TCHAR* const SaveSlot = TEXT("DabdabaBackend");
	const FName GooglePlaySubsystem(TEXT("GOOGLEPLAY"));
}

bool UDabdabaBackendSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	// Players sign in; dedicated servers use UDabdabaServerBackendSubsystem with the http key instead.
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UDabdabaBackendSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const UDabdabaSettings* Settings = UDabdabaSettings::Get();
	FDabdabaNakamaConfig Config;
	Config.BaseUrl = Settings->ResolveNakamaUrl();
	const FString KeyFromEnv = FPlatformMisc::GetEnvironmentVariable(TEXT("DABDABA_NAKAMA_SERVER_KEY"));
	Config.ServerKey = KeyFromEnv.IsEmpty() ? Settings->NakamaServerKey : KeyFromEnv;
	Config.TimeoutSeconds = Settings->RequestTimeoutSeconds;
	Client = MakeShared<FDabdabaNakamaClient>(Config);
	LoadSave();
	UE_LOG(LogDabdabaBackend, Log, TEXT("Backend client ready for %s"), *Config.BaseUrl);
}

void UDabdabaBackendSubsystem::Deinitialize()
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

int64 UDabdabaBackendSubsystem::NowUnix() const
{
	return FDateTime::UtcNow().ToUnixTimestamp();
}

bool UDabdabaBackendSubsystem::IsSignedIn() const
{
	return Session.IsValid(NowUnix()) || Session.CanRefresh(NowUnix());
}

void UDabdabaBackendSubsystem::LoadSave()
{
	SaveData = Cast<UDabdabaBackendSaveGame>(UGameplayStatics::LoadGameFromSlot(SaveSlot, 0));
	if (!SaveData)
	{
		SaveData = Cast<UDabdabaBackendSaveGame>(UGameplayStatics::CreateSaveGameObject(UDabdabaBackendSaveGame::StaticClass()));
	}
	if (SaveData && SaveData->InstallId.IsEmpty())
	{
		// A random id per install: no hardware identifier is collected (CLAUDE.md, DPDP data inventory).
		SaveData->InstallId = TEXT("dabdaba-") + FGuid::NewGuid().ToString(EGuidFormats::Digits).ToLower();
		PersistSave();
	}
}

void UDabdabaBackendSubsystem::PersistSave()
{
	if (SaveData && !UGameplayStatics::SaveGameToSlot(SaveData, SaveSlot, 0))
	{
		UE_LOG(LogDabdabaBackend, Warning, TEXT("Could not write the backend save slot"));
	}
}

void UDabdabaBackendSubsystem::SetLoginState(EDabdabaLoginState NewState, const FString& Reason)
{
	if (NewState == EDabdabaLoginState::Failed)
	{
		LastLoginError = Reason;
	}
	if (LoginState != NewState || NewState == EDabdabaLoginState::Failed)
	{
		LoginState = NewState;
		UE_LOG(LogDabdabaBackend, Log, TEXT("Login state %s %s"), *UEnum::GetValueAsString(NewState), *Reason);
		OnLoginStateChanged.Broadcast(NewState, Reason);
	}
}

void UDabdabaBackendSubsystem::SetSession(const FDabdabaNakamaSession& NewSession)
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

void UDabdabaBackendSubsystem::ClearSession()
{
	const bool bWasSignedIn = !Session.Token.IsEmpty();
	Session = FDabdabaNakamaSession();
	Profile = FDabdabaAccountProfile();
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

void UDabdabaBackendSubsystem::StartGuestLogin()
{
	if (!Client.IsValid() || !SaveData)
	{
		SetLoginState(EDabdabaLoginState::Failed, TEXT("backend_not_ready"));
		return;
	}
	SetLoginState(EDabdabaLoginState::Authenticating);
	AuthMethod = TEXT("device");
	TWeakObjectPtr<UDabdabaBackendSubsystem> WeakThis(this);
	Client->AuthenticateDevice(SaveData->InstallId, /*bCreate*/ true, FDabdabaNakamaAuthComplete::CreateLambda(
		[WeakThis](bool bOk, const FDabdabaNakamaSession& NewSession, const FString& Reason)
		{
			if (UDabdabaBackendSubsystem* Self = WeakThis.Get())
			{
				Self->HandleAuthenticated(bOk, NewSession, Reason, TEXT("device"));
			}
		}));
}

void UDabdabaBackendSubsystem::StartGoogleLogin()
{
	IOnlineSubsystem* Oss = IOnlineSubsystem::Get(GooglePlaySubsystem);
	const IOnlineIdentityPtr Identity = Oss ? Oss->GetIdentityInterface() : nullptr;
	if (!Identity.IsValid() || !Client.IsValid())
	{
		// Desktop and editor builds have no Google Play Games; the UI offers guest sign-in instead.
		SetLoginState(EDabdabaLoginState::Failed, TEXT("google_play_unavailable"));
		return;
	}
	SetLoginState(EDabdabaLoginState::Authenticating);
	AuthMethod = TEXT("google");
	if (GoogleLoginHandle.IsValid())
	{
		Identity->ClearOnLoginCompleteDelegate_Handle(0, GoogleLoginHandle);
	}
	TWeakObjectPtr<UDabdabaBackendSubsystem> WeakThis(this);
	GoogleLoginHandle = Identity->AddOnLoginCompleteDelegate_Handle(0, FOnLoginCompleteDelegate::CreateLambda(
		[WeakThis](int32 LocalUserNum, bool bWasSuccessful, const FUniqueNetId&, const FString& Error)
		{
			UDabdabaBackendSubsystem* Self = WeakThis.Get();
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
				Self->SetLoginState(EDabdabaLoginState::Failed, Error.IsEmpty() ? TEXT("google_sign_in_failed") : Error);
				return;
			}
			// With a server client id configured, the Google Play identity's auth token is the server auth code
			// that Nakama exchanges with Google (MANUAL steps in docs/manual/WS-D.md).
			const FString ServerAuthCode = Ident->GetAuthToken(LocalUserNum);
			Self->Client->AuthenticateGoogle(ServerAuthCode, /*bCreate*/ true, FDabdabaNakamaAuthComplete::CreateLambda(
				[WeakThis](bool bOk, const FDabdabaNakamaSession& NewSession, const FString& Reason)
				{
					if (UDabdabaBackendSubsystem* Inner = WeakThis.Get())
					{
						Inner->HandleAuthenticated(bOk, NewSession, Reason, TEXT("google"));
					}
				}));
		}));
	if (!Identity->Login(0, FOnlineAccountCredentials()))
	{
		Identity->ClearOnLoginCompleteDelegate_Handle(0, GoogleLoginHandle);
		GoogleLoginHandle.Reset();
		SetLoginState(EDabdabaLoginState::Failed, TEXT("google_sign_in_failed"));
	}
}

void UDabdabaBackendSubsystem::TryResumeSession()
{
	if (!Client.IsValid() || !SaveData || SaveData->RefreshToken.IsEmpty())
	{
		SetLoginState(EDabdabaLoginState::SignedOut);
		return;
	}
	SetLoginState(EDabdabaLoginState::Authenticating);
	AuthMethod = SaveData->AuthMethod;
	TWeakObjectPtr<UDabdabaBackendSubsystem> WeakThis(this);
	Client->RefreshSession(SaveData->RefreshToken, FDabdabaNakamaAuthComplete::CreateLambda(
		[WeakThis](bool bOk, const FDabdabaNakamaSession& NewSession, const FString& Reason)
		{
			UDabdabaBackendSubsystem* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			if (!bOk && Reason != TEXT("no_connection"))
			{
				// Expired or revoked: forget it so the title screen offers sign-in again.
				Self->ClearSession();
				Self->SetLoginState(EDabdabaLoginState::SignedOut, Reason);
				return;
			}
			Self->HandleAuthenticated(bOk, NewSession, Reason, Self->AuthMethod);
		}));
}

void UDabdabaBackendSubsystem::HandleAuthenticated(bool bOk, const FDabdabaNakamaSession& NewSession, const FString& Reason, const FString& Method)
{
	if (!bOk)
	{
		SetLoginState(EDabdabaLoginState::Failed, Reason);
		return;
	}
	AuthMethod = Method;
	SetSession(NewSession);
	FetchProfileAfterAuth();
}

bool UDabdabaBackendSubsystem::IsMissingProfileReason(const FString& Reason)
{
	return Reason == TEXT("profile_missing");
}

void UDabdabaBackendSubsystem::FetchProfileAfterAuth()
{
	TWeakObjectPtr<UDabdabaBackendSubsystem> WeakThis(this);
	CallRpc(TEXT("account_get_profile"), MakeShared<FJsonObject>(), FDabdabaRpcComplete::CreateLambda([WeakThis](const FDabdabaRpcResult& Result)
	{
		UDabdabaBackendSubsystem* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		FDabdabaAccountProfile Parsed;
		const bool bParsed = Result.bOk && Result.Payload.IsValid() && DabdabaBackendJson::ParseAccountProfile(*Result.Payload, Parsed);
		if (bParsed && Parsed.HasAgeDeclaration())
		{
			Self->Profile = Parsed;
			Self->OnProfileChanged.Broadcast(Self->Profile);
			Self->SetLoginState(EDabdabaLoginState::Ready);
			Self->ConnectRealtime();
			return;
		}
		if ((Result.bOk && (!bParsed || !Parsed.HasAgeDeclaration())) || IsMissingProfileReason(Result.Reason))
		{
			Self->SetLoginState(EDabdabaLoginState::NeedsAgeGate);
			return;
		}
		Self->SetLoginState(EDabdabaLoginState::Failed, Result.Reason);
	}));
}

bool UDabdabaBackendSubsystem::SubmitAgeGate(int32 BirthYear)
{
	const int32 ThisYear = FDateTime::UtcNow().GetYear();
	if (LoginState != EDabdabaLoginState::NeedsAgeGate || BirthYear < 1900 || BirthYear > ThisYear)
	{
		return false;
	}
	PendingBirthYear = BirthYear;
	SetLoginState(EDabdabaLoginState::NeedsConsent);
	return true;
}

void UDabdabaBackendSubsystem::SubmitConsent(const FString& ConsentVersion, bool bAnalytics, bool bCrashReports, bool bPersonalisedAds)
{
	if (LoginState != EDabdabaLoginState::NeedsConsent || PendingBirthYear <= 0 || ConsentVersion.IsEmpty())
	{
		return;
	}
	SetLoginState(EDabdabaLoginState::Bootstrapping);
	const TSharedRef<FJsonObject> Consents = MakeShared<FJsonObject>();
	Consents->SetBoolField(TEXT("analytics"), bAnalytics);
	Consents->SetBoolField(TEXT("crash_reports"), bCrashReports);
	Consents->SetBoolField(TEXT("personalised_ads"), bPersonalisedAds);
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetNumberField(TEXT("birth_year"), PendingBirthYear);
	Payload->SetStringField(TEXT("consent_version"), ConsentVersion);
	Payload->SetObjectField(TEXT("consents"), Consents);
	TWeakObjectPtr<UDabdabaBackendSubsystem> WeakThis(this);
	CallRpc(TEXT("account_bootstrap"), Payload, FDabdabaRpcComplete::CreateLambda([WeakThis](const FDabdabaRpcResult& Result)
	{
		UDabdabaBackendSubsystem* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		FDabdabaAccountProfile Parsed;
		if (!Result.bOk || !Result.Payload.IsValid() || !DabdabaBackendJson::ParseAccountProfile(*Result.Payload, Parsed))
		{
			// Back to the consent screen with the reason, so the player can retry without retyping the age.
			Self->SetLoginState(EDabdabaLoginState::Failed, Result.Reason.IsEmpty() ? TEXT("bootstrap_failed") : Result.Reason);
			Self->SetLoginState(EDabdabaLoginState::NeedsConsent, Result.Reason);
			return;
		}
		Self->PendingBirthYear = 0;
		Self->Profile = Parsed;
		Self->OnProfileChanged.Broadcast(Self->Profile);
		Self->SetLoginState(EDabdabaLoginState::Ready);
		Self->ConnectRealtime();
	}));
}

void UDabdabaBackendSubsystem::SignOut()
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
	SetLoginState(EDabdabaLoginState::SignedOut);
}

void UDabdabaBackendSubsystem::RefreshProfile()
{
	TWeakObjectPtr<UDabdabaBackendSubsystem> WeakThis(this);
	CallRpc(TEXT("account_get_profile"), MakeShared<FJsonObject>(), FDabdabaRpcComplete::CreateLambda([WeakThis](const FDabdabaRpcResult& Result)
	{
		UDabdabaBackendSubsystem* Self = WeakThis.Get();
		FDabdabaAccountProfile Parsed;
		if (Self && Result.bOk && Result.Payload.IsValid() && DabdabaBackendJson::ParseAccountProfile(*Result.Payload, Parsed))
		{
			Self->Profile = Parsed;
			Self->OnProfileChanged.Broadcast(Self->Profile);
		}
	}));
}

void UDabdabaBackendSubsystem::EnsureFreshSession(TFunction<void(bool)> Then)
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
	TWeakObjectPtr<UDabdabaBackendSubsystem> WeakThis(this);
	Client->RefreshSession(Session.RefreshToken, FDabdabaNakamaAuthComplete::CreateLambda(
		[WeakThis](bool bOk, const FDabdabaNakamaSession& NewSession, const FString& Reason)
		{
			UDabdabaBackendSubsystem* Self = WeakThis.Get();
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
				UE_LOG(LogDabdabaBackend, Warning, TEXT("Session refresh failed: %s"), *Reason);
			}
			TArray<TFunction<void(bool)>> Waiters = MoveTemp(Self->RefreshWaiters);
			for (TFunction<void(bool)>& Waiter : Waiters)
			{
				Waiter(bOk);
			}
		}));
}

void UDabdabaBackendSubsystem::CallRpc(const FString& RpcId, const TSharedRef<FJsonObject>& Payload, FDabdabaRpcComplete OnComplete)
{
	FQueuedRpc Call;
	Call.RpcId = RpcId;
	Call.PayloadJson = DabdabaBackendJson::Write(Payload);
	Call.OnComplete = MoveTemp(OnComplete);
	SendQueued(MoveTemp(Call));
}

void UDabdabaBackendSubsystem::SendQueued(FQueuedRpc&& InCall)
{
	if (InCall.RpcId.StartsWith(TEXT("srv_")))
	{
		// Server RPCs reject user sessions anyway; refusing here keeps the mistake out of the logs of the backend.
		FDabdabaRpcResult Result;
		Result.Reason = TEXT("server_rpc_from_client");
		InCall.OnComplete.ExecuteIfBound(Result);
		return;
	}
	TSharedRef<FQueuedRpc> Call = MakeShared<FQueuedRpc>(MoveTemp(InCall));
	TWeakObjectPtr<UDabdabaBackendSubsystem> WeakThis(this);
	EnsureFreshSession([WeakThis, Call](bool bFresh)
	{
		UDabdabaBackendSubsystem* Self = WeakThis.Get();
		if (!Self || !Self->Client.IsValid())
		{
			return;
		}
		if (!bFresh)
		{
			FDabdabaRpcResult Result;
			Result.Reason = TEXT("unauthenticated");
			Result.HttpStatus = 401;
			Call->OnComplete.ExecuteIfBound(Result);
			return;
		}
		Self->Client->CallRpc(Call->RpcId, Call->PayloadJson, Self->Session.Token, FDabdabaRpcComplete::CreateLambda([WeakThis, Call](const FDabdabaRpcResult& Result)
		{
			UDabdabaBackendSubsystem* Inner = WeakThis.Get();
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

void UDabdabaBackendSubsystem::CallRpcJson(const FString& RpcId, const FString& PayloadJson, const FDabdabaRpcCompleteDynamic& OnComplete)
{
	TSharedPtr<FJsonObject> Payload = DabdabaBackendJson::ParseObject(PayloadJson.IsEmpty() ? TEXT("{}") : PayloadJson);
	if (!Payload.IsValid())
	{
		FDabdabaRpcResultBP Bad;
		Bad.Reason = TEXT("bad_payload");
		OnComplete.ExecuteIfBound(Bad);
		return;
	}
	CallRpc(RpcId, Payload.ToSharedRef(), FDabdabaRpcComplete::CreateLambda([OnComplete](const FDabdabaRpcResult& Result)
	{
		OnComplete.ExecuteIfBound(FDabdabaRpcResultBP::FromResult(Result));
	}));
}

void UDabdabaBackendSubsystem::ListCharacters()
{
	TWeakObjectPtr<UDabdabaBackendSubsystem> WeakThis(this);
	CallRpc(TEXT("character_list"), MakeShared<FJsonObject>(), FDabdabaRpcComplete::CreateLambda([WeakThis](const FDabdabaRpcResult& Result)
	{
		if (UDabdabaBackendSubsystem* Self = WeakThis.Get())
		{
			const TArray<FDabdabaCharacterSummary> Characters = Result.bOk && Result.Payload.IsValid() ? DabdabaBackendJson::ParseCharacterList(*Result.Payload) : TArray<FDabdabaCharacterSummary>();
			Self->OnCharactersListed.Broadcast(Result.bOk, Characters);
		}
	}));
}

bool UDabdabaBackendSubsystem::RequestPermanentDeath(const FString& CharacterId, const FString& CharacterName, const FString& TypedConfirmation, FDabdabaRpcCompleteDynamic OnComplete)
{
	// The typed name must match exactly (case and spaces trimmed only): an accidental tap must never end a character.
	if (CharacterId.IsEmpty() || CharacterName.IsEmpty() || !TypedConfirmation.TrimStartAndEnd().Equals(CharacterName.TrimStartAndEnd(), ESearchCase::CaseSensitive))
	{
		return false;
	}
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	Payload->SetStringField(TEXT("character_id"), CharacterId);
	Payload->SetBoolField(TEXT("permanent_death"), true);
	CallRpc(TEXT("character_delete"), Payload, FDabdabaRpcComplete::CreateLambda([OnComplete](const FDabdabaRpcResult& Result)
	{
		OnComplete.ExecuteIfBound(FDabdabaRpcResultBP::FromResult(Result));
	}));
	return true;
}

void UDabdabaBackendSubsystem::ConnectRealtime()
{
	if (!Client.IsValid())
	{
		return;
	}
	if (!Socket.IsValid())
	{
		TWeakObjectPtr<UDabdabaBackendSubsystem> WeakThis(this);
		Socket = MakeShared<FDabdabaNakamaSocket>(Client->GetConfig().BaseUrl, FDabdabaSocketTokenProvider::CreateLambda([WeakThis]()
		{
			// Refresh ahead of a reconnect when the token is close to expiry; the next attempt picks up the new one.
			UDabdabaBackendSubsystem* Self = WeakThis.Get();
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
		Socket->OnStateChanged.BindLambda([WeakThis](EDabdabaSocketState State)
		{
			if (UDabdabaBackendSubsystem* Self = WeakThis.Get())
			{
				Self->OnSocketStateChanged.Broadcast(State);
			}
		});
		Socket->OnChatMessage.BindLambda([WeakThis](const FDabdabaChatMessage& Message)
		{
			if (UDabdabaBackendSubsystem* Self = WeakThis.Get())
			{
				Self->OnChatMessage.Broadcast(Message);
			}
		});
		Socket->OnChannelJoined.BindLambda([WeakThis](bool bOk, const FString& Target, const FString& ChannelIdOrReason)
		{
			if (UDabdabaBackendSubsystem* Self = WeakThis.Get())
			{
				Self->OnChannelJoined.Broadcast(bOk, Target, ChannelIdOrReason);
			}
		});
	}
	if (Socket->GetState() == EDabdabaSocketState::Disconnected)
	{
		Socket->Connect();
	}
}

void UDabdabaBackendSubsystem::JoinChatChannel(const FString& Target, EDabdabaChatChannelType Type, bool bPersistence)
{
	ConnectRealtime();
	if (Socket.IsValid() && !Target.IsEmpty())
	{
		Socket->JoinChannel(Target, Type, bPersistence);
	}
}

void UDabdabaBackendSubsystem::LeaveChatChannel(const FString& ChannelId)
{
	if (Socket.IsValid())
	{
		Socket->LeaveChannel(ChannelId);
	}
}

bool UDabdabaBackendSubsystem::SendChatMessage(const FString& ChannelId, const FString& Text)
{
	if (!Socket.IsValid() || Text.TrimStartAndEnd().IsEmpty())
	{
		return false;
	}
	const TSharedRef<FJsonObject> Content = MakeShared<FJsonObject>();
	Content->SetStringField(TEXT("text"), Text.Left(500));
	return Socket->SendChannelMessage(ChannelId, Content);
}

EDabdabaSocketState UDabdabaBackendSubsystem::GetSocketState() const
{
	return Socket.IsValid() ? Socket->GetState() : EDabdabaSocketState::Disconnected;
}

#if DABDABA_WITH_DEBUG_COMMANDS
namespace
{
	UDabdabaBackendSubsystem* FindBackend(UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		return GameInstance ? GameInstance->GetSubsystem<UDabdabaBackendSubsystem>() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs GBackendStatus(TEXT("Dabdaba.Backend.Status"), TEXT("Prints the login state, user id and socket state."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (const UDabdabaBackendSubsystem* Backend = FindBackend(World))
			{
				UE_LOG(LogDabdabaBackend, Display, TEXT("Login %s, user %s, token expires %lld, socket %s, last error '%s'"),
					*UEnum::GetValueAsString(Backend->GetLoginState()), *Backend->GetSession().UserId, Backend->GetSession().ExpiresAtUnix,
					*UEnum::GetValueAsString(Backend->GetSocketState()), *Backend->GetLastLoginError());
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GBackendGuest(TEXT("Dabdaba.Backend.LoginGuest"), TEXT("Signs in as a guest with this install's id."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			if (UDabdabaBackendSubsystem* Backend = FindBackend(World))
			{
				Backend->StartGuestLogin();
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs GBackendRpc(TEXT("Dabdaba.Backend.Rpc"), TEXT("Dabdaba.Backend.Rpc <rpc_id> [json]: calls a client RPC and logs the result."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UDabdabaBackendSubsystem* Backend = FindBackend(World);
			if (!Backend || Args.Num() < 1)
			{
				return;
			}
			FString Json = TEXT("{}");
			if (Args.Num() > 1)
			{
				Json = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
			}
			const TSharedPtr<FJsonObject> Payload = DabdabaBackendJson::ParseObject(Json);
			if (!Payload.IsValid())
			{
				UE_LOG(LogDabdabaBackend, Error, TEXT("Payload is not a JSON object"));
				return;
			}
			const FString RpcId = Args[0];
			Backend->CallRpc(RpcId, Payload.ToSharedRef(), FDabdabaRpcComplete::CreateLambda([RpcId](const FDabdabaRpcResult& Result)
			{
				UE_LOG(LogDabdabaBackend, Display, TEXT("%s -> ok %d, http %d, reason '%s', payload %s"), *RpcId, Result.bOk ? 1 : 0, Result.HttpStatus, *Result.Reason,
					Result.Payload.IsValid() ? *DabdabaBackendJson::Write(Result.Payload.ToSharedRef()) : TEXT("null"));
			}));
		}));

	FAutoConsoleCommandWithWorldAndArgs GBackendChat(TEXT("Dabdaba.Backend.Chat"), TEXT("Dabdaba.Backend.Chat <channel_id> <text>: sends a chat message."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UDabdabaBackendSubsystem* Backend = FindBackend(World);
			if (Backend && Args.Num() >= 2)
			{
				const bool bSent = Backend->SendChatMessage(Args[0], FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")));
				UE_LOG(LogDabdabaBackend, Display, TEXT("Chat sent: %d"), bSent ? 1 : 0);
			}
		}));
}
#endif // DABDABA_WITH_DEBUG_COMMANDS
