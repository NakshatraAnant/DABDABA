// Copyright [Working title]. All rights reserved.

#include "Social/BharatVoiceProvider.h"

#include "Social/BharatSocialTypes.h"
#include "VoiceChat.h"
#include "VoiceChatResult.h"

void FBharatNullVoiceProvider::Join(const FBharatVoiceRoomAccess& Access)
{
	UE_LOG(LogBharatSocial, Verbose, TEXT("No voice transport: room %s not joined"), *Access.RoomName);
}

TSharedPtr<FBharatEosVoiceProvider> FBharatEosVoiceProvider::Create()
{
	IVoiceChat* Interface = IVoiceChat::Get();
	if (!Interface)
	{
		return nullptr;
	}
	const TSharedRef<FBharatEosVoiceProvider> Provider = MakeShared<FBharatEosVoiceProvider>();
	Provider->Voice = Interface;
	return Provider;
}

FBharatEosVoiceProvider::~FBharatEosVoiceProvider()
{
	if (Voice && User)
	{
		Voice->ReleaseUser(User);
	}
}

void FBharatEosVoiceProvider::Fail(const TCHAR* Step, const FString& Detail)
{
	bJoined = false;
	// Credentials never reach the log, only the step and the provider's error code.
	UE_LOG(LogBharatSocial, Warning, TEXT("Voice %s failed: %s"), Step, *Detail);
}

void FBharatEosVoiceProvider::Join(const FBharatVoiceRoomAccess& Access)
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
	Voice->Initialize(FOnVoiceChatInitializeCompleteDelegate::CreateSP(this, &FBharatEosVoiceProvider::HandleInitialized));
}

void FBharatEosVoiceProvider::HandleInitialized(const FVoiceChatResult& Result)
{
	Result.IsSuccess() ? Connect() : Fail(TEXT("initialise"), Result.ErrorCode);
}

void FBharatEosVoiceProvider::Connect()
{
	if (Voice->IsConnected())
	{
		Login();
		return;
	}
	Voice->Connect(FOnVoiceChatConnectCompleteDelegate::CreateSP(this, &FBharatEosVoiceProvider::HandleConnected));
}

void FBharatEosVoiceProvider::HandleConnected(const FVoiceChatResult& Result)
{
	Result.IsSuccess() ? Login() : Fail(TEXT("connect"), Result.ErrorCode);
}

void FBharatEosVoiceProvider::Login()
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
	User->Login(PLATFORMUSERID_NONE, Wanted.ParticipantId, FString(), FOnVoiceChatLoginCompleteDelegate::CreateSP(this, &FBharatEosVoiceProvider::HandleLoggedIn));
}

void FBharatEosVoiceProvider::HandleLoggedIn(const FString&, const FVoiceChatResult& Result)
{
	Result.IsSuccess() ? JoinRoom() : Fail(TEXT("login"), Result.ErrorCode);
}

void FBharatEosVoiceProvider::JoinRoom()
{
	if (Wanted.IsValid())
	{
		User->TransmitToNoChannels();
		User->JoinChannel(Wanted.RoomName, Wanted.Credentials, EVoiceChatChannelType::NonPositional,
			FOnVoiceChatChannelJoinCompleteDelegate::CreateSP(this, &FBharatEosVoiceProvider::HandleJoined));
	}
}

void FBharatEosVoiceProvider::HandleJoined(const FString& ChannelName, const FVoiceChatResult& Result)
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

void FBharatEosVoiceProvider::Leave()
{
	if (User && bJoined)
	{
		User->TransmitToNoChannels();
		User->LeaveChannel(Wanted.RoomName, FOnVoiceChatChannelLeaveCompleteDelegate());
	}
	bJoined = false;
	bTransmitWanted = false;
	AppliedGains.Reset();
	Wanted = FBharatVoiceRoomAccess();
}

void FBharatEosVoiceProvider::SetTransmitting(bool bTransmit)
{
	bTransmitWanted = bTransmit;
	if (User && bJoined)
	{
		bTransmit ? User->TransmitToAllChannels() : User->TransmitToNoChannels();
	}
}

void FBharatEosVoiceProvider::SetParticipantGain(const FString& ParticipantId, float Gain)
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

bool FBharatEosVoiceProvider::IsParticipantTalking(const FString& ParticipantId) const
{
	return User && bJoined && User->IsPlayerTalking(ParticipantId);
}

bool FBharatEosVoiceProvider::IsLocalMicActive() const
{
	return User && bJoined && User->IsPlayerTalking(User->GetLoggedInPlayerName());
}
