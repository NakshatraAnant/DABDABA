// Copyright [Working title]. All rights reserved.

#include "Rules/VoiceRules.h"

#include "Rules/RulesCommon.h"

namespace bharat::rules
{
	double VoiceRangeMeters(EVoiceMode Mode, const FVoiceRangeConfig& Config)
	{
		switch (Mode)
		{
		case EVoiceMode::Whisper:
			return Config.WhisperMeters;
		case EVoiceMode::Shout:
			return Config.ShoutMeters;
		case EVoiceMode::Talk:
		default:
			return Config.TalkMeters;
		}
	}

	double ProximityGain(double DistanceMeters, EVoiceMode Mode, const FVoiceRangeConfig& Config)
	{
		const double Range = VoiceRangeMeters(Mode, Config);
		if (!(DistanceMeters >= 0.0) || Range <= 0.0 || DistanceMeters >= Range)
		{
			return DistanceMeters < 0.0 ? 1.0 : 0.0;
		}
		const double Full = Range * Clamp(Config.FullVolumeFraction, 0.0, 1.0);
		if (DistanceMeters <= Full)
		{
			return 1.0;
		}
		const double T = (DistanceMeters - Full) / (Range - Full);
		return (1.0 - T) * (1.0 - T);
	}

	EVoiceAvailability LocalVoiceAvailability(bool bVerifiedAdult, bool bEnabledInSettings, bool bMicrophonePermission)
	{
		if (!bVerifiedAdult)
		{
			return EVoiceAvailability::NotVerifiedAdult;
		}
		if (!bEnabledInSettings)
		{
			return EVoiceAvailability::DisabledInSettings;
		}
		if (!bMicrophonePermission)
		{
			return EVoiceAvailability::NoMicrophonePermission;
		}
		return EVoiceAvailability::Available;
	}

	FTransmitDecision DecideTransmit(EVoiceAvailability Availability, bool bPushToTalk, bool bPushToTalkHeld, bool bOpenMicVoiceDetected,
		bool bShadowMuted)
	{
		FTransmitDecision Decision;
		if (Availability != EVoiceAvailability::Available)
		{
			return Decision;
		}
		const bool bWantsToTalk = bPushToTalk ? bPushToTalkHeld : bOpenMicVoiceDetected;
		Decision.bShowTalking = bWantsToTalk;
		Decision.bSendAudio = bWantsToTalk && !bShadowMuted;
		return Decision;
	}

	double ListenerGain(const FVoiceListener& Listener, const FVoicePeer& Speaker, double DistanceMeters, const FVoiceRangeConfig& Config)
	{
		// Both sides must be verified adults: a minor never hears adult voice either (Game design, "Age").
		if (!Listener.bVerifiedAdult || !Speaker.bVerifiedAdult || !Listener.bVoiceEnabled)
		{
			return 0.0;
		}
		if (Listener.bMutedSpeaker || Listener.bBlocked || Speaker.bShadowMuted)
		{
			return 0.0;
		}
		return ProximityGain(DistanceMeters, Speaker.Mode, Config) * Clamp(Listener.VoiceVolume, 0.0, 1.0);
	}

	double TargetDuckVolume(bool bAnyAudibleSpeaker, const FDuckConfig& Config)
	{
		return bAnyAudibleSpeaker ? Clamp(Config.DuckedVolume, 0.0, 1.0) : 1.0;
	}

	double StepDuckVolume(double Current, double Target, double DeltaSeconds, const FDuckConfig& Config)
	{
		if (DeltaSeconds <= 0.0)
		{
			return Current;
		}
		const double Span = 1.0 - Clamp(Config.DuckedVolume, 0.0, 1.0);
		if (Span <= 0.0)
		{
			return Target;
		}
		if (Target < Current)
		{
			const double Rate = Config.AttackSeconds > 0.0 ? Span / Config.AttackSeconds : 1e9;
			const double Next = Current - Rate * DeltaSeconds;
			return Next < Target ? Target : Next;
		}
		const double Rate = Config.ReleaseSeconds > 0.0 ? Span / Config.ReleaseSeconds : 1e9;
		const double Next = Current + Rate * DeltaSeconds;
		return Next > Target ? Target : Next;
	}
}
