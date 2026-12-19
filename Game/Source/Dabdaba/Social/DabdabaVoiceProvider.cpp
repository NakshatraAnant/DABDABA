// Copyright DABDABA. All rights reserved.

#include "Social/DabdabaVoiceProvider.h"

#include "Social/DabdabaSocialTypes.h"
#include "VoiceChat.h"
#include "VoiceChatResult.h"

#if DABDABA_WITH_EOS
#include "IEOSSDKManager.h"
#include "eos_connect.h"
#include "eos_sdk.h"

namespace
{
	struct FConnectRequest
	{
		EOS_HConnect Connect = nullptr;
		TFunction<void(bool)> OnDone;
	};

	/** Takes ownership of the request Epic's callback carries. */
	void FinishConnect(void* ClientData, EOS_EResult Code, const TCHAR* Step)
	{
		const TUniquePtr<FConnectRequest> Request(static_cast<FConnectRequest*>(ClientData));
		const bool bOk = Code == EOS_EResult::EOS_Success;
		UE_CLOG(!bOk, LogDabdabaSocial, Warning, TEXT("Voice account %s failed: %hs"), Step, EOS_EResult_ToString(Code));
		Request->OnDone(bOk);
	}

	void EOS_CALL HandleUserCreated(const EOS_Connect_CreateUserCallbackInfo* Info)
	{
		if (EOS_EResult_IsOperationComplete(Info->ResultCode))
		{
			FinishConnect(Info->ClientData, Info->ResultCode, TEXT("creation"));
		}
	}

	void EOS_CALL HandleConnectLogin(const EOS_Connect_LoginCallbackInfo* Info)
	{
		if (!EOS_EResult_IsOperationComplete(Info->ResultCode))
		{
			return; // the SDK is retrying and calls again
		}
		if (Info->ResultCode == EOS_EResult::EOS_InvalidUser && Info->ContinuanceToken)
		{
			// First time on voice: Epic stores our random account id and nothing else about the player.
			EOS_Connect_CreateUserOptions Options = {};
			Options.ApiVersion = EOS_CONNECT_CREATEUSER_API_LATEST;
			Options.ContinuanceToken = Info->ContinuanceToken;
			EOS_Connect_CreateUser(static_cast<FConnectRequest*>(Info->ClientData)->Connect, &Options, Info->ClientData, &HandleUserCreated);
			return;
		}
		FinishConnect(Info->ClientData, Info->ResultCode, TEXT("sign-in"));
	}
}
#endif

void FDabdabaNullVoiceProvider::Join(const FDabdabaVoiceRoomAccess& Access)
{
	UE_LOG(LogDabdabaSocial, Verbose, TEXT("No voice transport: room %s not joined"), *Access.RoomName);
}

TSharedPtr<FDabdabaEosVoiceProvider> FDabdabaEosVoiceProvider::Create()
{
	IVoiceChat* Interface = IVoiceChat::Get();
	if (!Interface)
	{
		return nullptr;
	}
	const TSharedRef<FDabdabaEosVoiceProvider> Provider = MakeShared<FDabdabaEosVoiceProvider>();
	Provider->Voice = Interface;
	return Provider;
}

FDabdabaEosVoiceProvider::~FDabdabaEosVoiceProvider()
{
	if (Voice && User)
	{
		Voice->ReleaseUser(User);
	}
}

void FDabdabaEosVoiceProvider::Fail(const TCHAR* Step, const FString& Detail)
{
	bJoined = false;
	// Credentials never reach the log, only the step and the provider's error code.
	UE_LOG(LogDabdabaSocial, Warning, TEXT("Voice %s failed: %s"), Step, *Detail);
}

void FDabdabaEosVoiceProvider::SignIn(const FString& SessionToken, TFunction<void(bool)> OnDone)
{
	if (Voice->IsInitialized())
	{
		ConnectAccount(SessionToken, MoveTemp(OnDone));
		return;
	}
	// Initialising the voice plugin starts Epic's SDK, which the account step needs.
	const TWeakPtr<FDabdabaEosVoiceProvider> WeakThis = AsShared();
	Voice->Initialize(FOnVoiceChatInitializeCompleteDelegate::CreateLambda([WeakThis, SessionToken, OnDone](const FVoiceChatResult& Result)
	{
		const TSharedPtr<FDabdabaEosVoiceProvider> Self = WeakThis.Pin();
		if (!Self.IsValid())
		{
			return;
		}
		if (!Result.IsSuccess())
		{
			Self->Fail(TEXT("initialise"), Result.ErrorCode);
			OnDone(false);
			return;
		}
		Self->ConnectAccount(SessionToken, OnDone);
	}));
}

void FDabdabaEosVoiceProvider::ConnectAccount(const FString& SessionToken, TFunction<void(bool)> OnDone)
{
#if DABDABA_WITH_EOS
	IEOSSDKManager* Manager = IEOSSDKManager::Get();
	const TArray<IEOSPlatformHandlePtr> Platforms = Manager ? Manager->GetActivePlatforms() : TArray<IEOSPlatformHandlePtr>();
	const EOS_HConnect ConnectHandle = Platforms.Num() > 0 && Platforms[0].IsValid() ? EOS_Platform_GetConnectInterface(*Platforms[0]) : nullptr;
	if (ConnectHandle)
	{
		const FTCHARToUTF8 Token(*SessionToken);
		EOS_Connect_Credentials Credentials = {};
		Credentials.ApiVersion = EOS_CONNECT_CREDENTIALS_API_LATEST;
		Credentials.Token = Token.Get();
		Credentials.Type = EOS_EExternalCredentialType::EOS_ECT_OPENID_ACCESS_TOKEN;
		EOS_Connect_LoginOptions Options = {};
		Options.ApiVersion = EOS_CONNECT_LOGIN_API_LATEST;
		Options.Credentials = &Credentials;
		FConnectRequest* Request = new FConnectRequest{ConnectHandle, MoveTemp(OnDone)};
		EOS_Connect_Login(ConnectHandle, &Options, Request, &HandleConnectLogin);
		return;
	}
#endif
	Fail(TEXT("sign-in"), TEXT("no voice platform"));
	OnDone(false);
}

void FDabdabaEosVoiceProvider::Join(const FDabdabaVoiceRoomAccess& Access)
{
	Leave();
	if (!Access.IsValid())
	{
		return;
	}
	Wanted = Access;
	if (Voice->IsInitialized())
	{
		Connect();
		return;
	}
	Voice->Initialize(FOnVoiceChatInitializeCompleteDelegate::CreateSP(this, &FDabdabaEosVoiceProvider::HandleInitialized));
}

void FDabdabaEosVoiceProvider::HandleInitialized(const FVoiceChatResult& Result)
{
	Result.IsSuccess() ? Connect() : Fail(TEXT("initialise"), Result.ErrorCode);
}

void FDabdabaEosVoiceProvider::Connect()
{
	if (Voice->IsConnected())
	{
		Login();
		return;
	}
	Voice->Connect(FOnVoiceChatConnectCompleteDelegate::CreateSP(this, &FDabdabaEosVoiceProvider::HandleConnected));
}

void FDabdabaEosVoiceProvider::HandleConnected(const FVoiceChatResult& Result)
{
	Result.IsSuccess() ? Login() : Fail(TEXT("connect"), Result.ErrorCode);
}

void FDabdabaEosVoiceProvider::Login()
{
	if (!User)
	{
		User = Voice->CreateUser();
	}
	if (!User)
	{
		Fail(TEXT("login"), TEXT("no user"));
		return;
	}
	if (User->IsLoggedIn())
	{
		JoinRoom();
		return;
	}
	User->Login(PLATFORMUSERID_NONE, Wanted.ParticipantId, FString(), FOnVoiceChatLoginCompleteDelegate::CreateSP(this, &FDabdabaEosVoiceProvider::HandleLoggedIn));
}

void FDabdabaEosVoiceProvider::HandleLoggedIn(const FString&, const FVoiceChatResult& Result)
{
	Result.IsSuccess() ? JoinRoom() : Fail(TEXT("login"), Result.ErrorCode);
}

void FDabdabaEosVoiceProvider::JoinRoom()
{
	if (Wanted.IsValid())
	{
		User->TransmitToNoChannels();
		User->JoinChannel(Wanted.RoomName, Wanted.Credentials, EVoiceChatChannelType::NonPositional,
			FOnVoiceChatChannelJoinCompleteDelegate::CreateSP(this, &FDabdabaEosVoiceProvider::HandleJoined));
	}
}

void FDabdabaEosVoiceProvider::HandleJoined(const FString& ChannelName, const FVoiceChatResult& Result)
{
	if (!Result.IsSuccess())
	{
		Fail(TEXT("join"), Result.ErrorCode);
		return;
	}
	bJoined = ChannelName == Wanted.RoomName;
	// The token is single-use from here on; do not keep it in memory.
	Wanted.Credentials.Reset();
	SetTransmitting(bTransmitWanted);
	for (const TPair<FString, float>& Pair : AppliedGains)
	{
		User->SetPlayerVolume(Pair.Key, Pair.Value);
	}
}

void FDabdabaEosVoiceProvider::Leave()
{
	if (User && bJoined)
	{
		User->TransmitToNoChannels();
		User->LeaveChannel(Wanted.RoomName, FOnVoiceChatChannelLeaveCompleteDelegate());
	}
	bJoined = false;
	bTransmitWanted = false;
	AppliedGains.Reset();
	Wanted = FDabdabaVoiceRoomAccess();
}

void FDabdabaEosVoiceProvider::SetTransmitting(bool bTransmit)
{
	bTransmitWanted = bTransmit;
	if (User && bJoined)
	{
		bTransmit ? User->TransmitToAllChannels() : User->TransmitToNoChannels();
	}
}

void FDabdabaEosVoiceProvider::SetParticipantGain(const FString& ParticipantId, float Gain)
{
	const float* Applied = AppliedGains.Find(ParticipantId);
	if (Applied && FMath::IsNearlyEqual(*Applied, Gain, 0.02f))
	{
		return;
	}
	AppliedGains.Add(ParticipantId, Gain);
	if (User && bJoined)
	{
		User->SetPlayerMuted(ParticipantId, Gain <= KINDA_SMALL_NUMBER);
		User->SetPlayerVolume(ParticipantId, Gain);
	}
}

bool FDabdabaEosVoiceProvider::IsParticipantTalking(const FString& ParticipantId) const
{
	return User && bJoined && User->IsPlayerTalking(ParticipantId);
}

bool FDabdabaEosVoiceProvider::IsLocalMicActive() const
{
	return User && bJoined && User->IsPlayerTalking(User->GetLoggedInPlayerName());
}
