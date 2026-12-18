// Copyright [Working title]. All rights reserved.
//
// Proximity voice rules (docs/01_Game_design.md, "Proximity voice": whisper 3 m, talk 12 m, shout 30 m, verified 18+
// only, mute anyone, push-to-talk by default; DECISIONS.md D-035, D-040). The voice provider only carries audio; who
// may speak, who may hear and how loud are decided here.

#pragma once

namespace bharat::rules
{
	enum class EVoiceMode : int
	{
		Whisper,
		Talk,
		Shout
	};

	struct FVoiceRangeConfig
	{
		double WhisperMeters = 3.0;
		double TalkMeters = 12.0;
		double ShoutMeters = 30.0;
		/** Share of the range heard at full volume before the fall-off starts. */
		double FullVolumeFraction = 0.35;
	};

	double VoiceRangeMeters(EVoiceMode Mode, const FVoiceRangeConfig& Config = {});

	/** 1 inside the full-volume radius, a smooth (1 - t)^2 fall-off to 0 at the edge, 0 beyond. */
	double ProximityGain(double DistanceMeters, EVoiceMode Mode, const FVoiceRangeConfig& Config = {});

	enum class EVoiceAvailability : int
	{
		Available,
		/** Under 18 or not verified by platform age signals (D-035): text chat and quick phrases only. */
		NotVerifiedAdult,
		DisabledInSettings,
		NoMicrophonePermission
	};

	/** Availability for the local player. Shadow-mute is deliberately not a reason here: the player must not notice it. */
	EVoiceAvailability LocalVoiceAvailability(bool bVerifiedAdult, bool bEnabledInSettings, bool bMicrophonePermission);

	struct FTransmitDecision
	{
		/** Show the local "you are talking" indicator. */
		bool bShowTalking = false;
		/** Actually send audio to the voice service. False for shadow-muted players, who still see the indicator. */
		bool bSendAudio = false;
	};

	FTransmitDecision DecideTransmit(EVoiceAvailability Availability, bool bPushToTalk, bool bPushToTalkHeld, bool bOpenMicVoiceDetected,
		bool bShadowMuted);

	struct FVoicePeer
	{
		bool bVerifiedAdult = false;
		bool bShadowMuted = false;
		EVoiceMode Mode = EVoiceMode::Talk;
	};

	struct FVoiceListener
	{
		bool bVerifiedAdult = false;
		bool bVoiceEnabled = true;
		/** The listener muted this speaker (local choice). */
		bool bMutedSpeaker = false;
		/** Either side blocked the other (blocks are mutual for voice). */
		bool bBlocked = false;
		/** 0..1 voice volume from the listener's settings. */
		double VoiceVolume = 1.0;
	};

	/** Volume (0..1) at which the listener hears the speaker. 0 means the speaker is muted for this listener. */
	double ListenerGain(const FVoiceListener& Listener, const FVoicePeer& Speaker, double DistanceMeters, const FVoiceRangeConfig& Config = {});

	struct FDuckConfig
	{
		/** Music and ambience volume while someone audible is speaking. */
		double DuckedVolume = 0.35;
		double AttackSeconds = 0.15;
		double ReleaseSeconds = 0.8;
	};

	double TargetDuckVolume(bool bAnyAudibleSpeaker, const FDuckConfig& Config = {});

	/** Moves the current duck volume towards the target at the attack (down) or release (up) rate. */
	double StepDuckVolume(double Current, double Target, double DeltaSeconds, const FDuckConfig& Config = {});
}
