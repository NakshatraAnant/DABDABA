// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"

class IVoiceChat;
class IVoiceChatUser;
struct FVoiceChatResult;

/** Access to one voice room, issued by the backend for one participant. Never stored or logged. */
struct DABDABA_API FDabdabaVoiceRoomAccess
{
	FString RoomName;
	/** The participant id this player uses in the room (an EOS product user id). */
	FString ParticipantId;
	/** Provider-specific join credentials (EOS: {"client_base_url":..., "participant_token":...}). */
	FString Credentials;

	bool IsValid() const { return !RoomName.IsEmpty() && !ParticipantId.IsEmpty() && !Credentials.IsEmpty(); }
};

/** Voice transport. The voice subsystem owns all the rules; a provider only moves audio. */
class DABDABA_API IDabdabaVoiceProvider
{
public:
	virtual ~IDabdabaVoiceProvider() = default;

	virtual FString GetName() const = 0;
	/**
	 * Signs this device in to the voice service, creating the player's account there the first time. The token is the
	 * game session token; the service asks our backend who it belongs to. OnDone(false) when there is no service.
	 */
	virtual void SignIn(const FString& SessionToken, TFunction<void(bool)> OnDone) = 0;
	virtual void Join(const FDabdabaVoiceRoomAccess& Access) = 0;
	virtual void Leave() = 0;
	virtual bool IsConnected() const = 0;
	virtual void SetTransmitting(bool bTransmit) = 0;
	/** 0 silences a participant; 1 is full volume. */
	virtual void SetParticipantGain(const FString& ParticipantId, float Gain) = 0;
	virtual bool IsParticipantTalking(const FString& ParticipantId) const = 0;
	/** Open-mic detection for players who turned push-to-talk off. */
	virtual bool IsLocalMicActive() const = 0;
};

/** Used on servers, in tests and whenever the voice plugin is missing: it never connects and never carries audio. */
class DABDABA_API FDabdabaNullVoiceProvider : public IDabdabaVoiceProvider
{
public:
	virtual FString GetName() const override { return TEXT("none"); }
	virtual void SignIn(const FString&, TFunction<void(bool)> OnDone) override { OnDone(false); }
	virtual void Join(const FDabdabaVoiceRoomAccess& Access) override;
	virtual void Leave() override { bTransmitting = false; }
	virtual bool IsConnected() const override { return false; }
	virtual void SetTransmitting(bool bTransmit) override { bTransmitting = bTransmit; }
	virtual void SetParticipantGain(const FString& ParticipantId, float Gain) override { Gains.Add(ParticipantId, Gain); }
	virtual bool IsParticipantTalking(const FString&) const override { return false; }
	virtual bool IsLocalMicActive() const override { return false; }

	/** For tests: what the rules asked for. */
	bool bTransmitting = false;
	TMap<FString, float> Gains;
};

/** Epic Online Services voice through the engine's IVoiceChat interface (EOSVoiceChat plugin). */
class DABDABA_API FDabdabaEosVoiceProvider : public IDabdabaVoiceProvider, public TSharedFromThis<FDabdabaEosVoiceProvider>
{
public:
	/** Null when the EOSVoiceChat plugin is not loaded. */
	static TSharedPtr<FDabdabaEosVoiceProvider> Create();
	virtual ~FDabdabaEosVoiceProvider() override;

	virtual FString GetName() const override { return TEXT("eos"); }
	virtual void SignIn(const FString& SessionToken, TFunction<void(bool)> OnDone) override;
	virtual void Join(const FDabdabaVoiceRoomAccess& Access) override;
	virtual void Leave() override;
	virtual bool IsConnected() const override { return bJoined; }
	virtual void SetTransmitting(bool bTransmit) override;
	virtual void SetParticipantGain(const FString& ParticipantId, float Gain) override;
	virtual bool IsParticipantTalking(const FString& ParticipantId) const override;
	virtual bool IsLocalMicActive() const override;

private:
	void HandleInitialized(const FVoiceChatResult& Result);
	void HandleConnected(const FVoiceChatResult& Result);
	void HandleLoggedIn(const FString& PlayerName, const FVoiceChatResult& Result);
	void HandleJoined(const FString& ChannelName, const FVoiceChatResult& Result);
	void ConnectAccount(const FString& SessionToken, TFunction<void(bool)> OnDone);
	void Connect();
	void Login();
	void JoinRoom();
	void Fail(const TCHAR* Step, const FString& Detail);

	IVoiceChat* Voice = nullptr;
	IVoiceChatUser* User = nullptr;
	FDabdabaVoiceRoomAccess Wanted;
	bool bJoined = false;
	bool bTransmitWanted = false;
	TMap<FString, float> AppliedGains;
};
