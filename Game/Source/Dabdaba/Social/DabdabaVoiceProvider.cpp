// Copyright DABDABA. All rights reserved.

#include "Social/DabdabaVoiceProvider.h"

#include "Social/DabdabaSocialTypes.h"
#include "VoiceChat.h"
#include "VoiceChatResult.h"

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
