// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/VoiceRules.h"

using namespace dabdaba::rules;

DABDABA_TEST(VoiceRules, RangesMatchTheDesign)
{
	DABDABA_CHECK_NEAR(VoiceRangeMeters(EVoiceMode::Whisper), 3.0, 1e-9);
	DABDABA_CHECK_NEAR(VoiceRangeMeters(EVoiceMode::Talk), 12.0, 1e-9);
	DABDABA_CHECK_NEAR(VoiceRangeMeters(EVoiceMode::Shout), 30.0, 1e-9);
}

DABDABA_TEST(VoiceRules, ProximityFallOff)
{
	DABDABA_CHECK_NEAR(ProximityGain(0.0, EVoiceMode::Talk), 1.0, 1e-9);
	DABDABA_CHECK_NEAR(ProximityGain(4.0, EVoiceMode::Talk), 1.0, 1e-9);   // inside 35% of 12 m
	DABDABA_CHECK(ProximityGain(8.0, EVoiceMode::Talk) < 1.0);
	DABDABA_CHECK(ProximityGain(8.0, EVoiceMode::Talk) > 0.0);
	DABDABA_CHECK_NEAR(ProximityGain(12.0, EVoiceMode::Talk), 0.0, 1e-9);
	DABDABA_CHECK_NEAR(ProximityGain(3.5, EVoiceMode::Whisper), 0.0, 1e-9);
	DABDABA_CHECK(ProximityGain(25.0, EVoiceMode::Shout) > 0.0);
	// Monotonic: further is never louder.
	double Last = 1.0;
	for (double D = 0.0; D <= 30.0; D += 0.5)
	{
		const double G = ProximityGain(D, EVoiceMode::Shout);
		DABDABA_CHECK(G <= Last + 1e-12);
		Last = G;
	}
}

DABDABA_TEST(VoiceRules, OnlyVerifiedAdultsTalkAndHear)
{
	DABDABA_CHECK(LocalVoiceAvailability(false, true, true) == EVoiceAvailability::NotVerifiedAdult);
	DABDABA_CHECK(LocalVoiceAvailability(true, false, true) == EVoiceAvailability::DisabledInSettings);
	DABDABA_CHECK(LocalVoiceAvailability(true, true, false) == EVoiceAvailability::NoMicrophonePermission);
	DABDABA_CHECK(LocalVoiceAvailability(true, true, true) == EVoiceAvailability::Available);

	FVoiceListener Adult;
	Adult.bVerifiedAdult = true;
	FVoicePeer Speaker;
	Speaker.bVerifiedAdult = true;
	DABDABA_CHECK_NEAR(ListenerGain(Adult, Speaker, 1.0), 1.0, 1e-9);

	FVoiceListener Minor = Adult;
	Minor.bVerifiedAdult = false;
	DABDABA_CHECK_NEAR(ListenerGain(Minor, Speaker, 1.0), 0.0, 1e-9);

	FVoicePeer Unverified = Speaker;
	Unverified.bVerifiedAdult = false;
	DABDABA_CHECK_NEAR(ListenerGain(Adult, Unverified, 1.0), 0.0, 1e-9);
}

DABDABA_TEST(VoiceRules, MuteBlockAndShadowMute)
{
	FVoiceListener Listener;
	Listener.bVerifiedAdult = true;
	FVoicePeer Speaker;
	Speaker.bVerifiedAdult = true;

	FVoiceListener Muted = Listener;
	Muted.bMutedSpeaker = true;
	DABDABA_CHECK_NEAR(ListenerGain(Muted, Speaker, 1.0), 0.0, 1e-9);

	FVoiceListener Blocked = Listener;
	Blocked.bBlocked = true;
	DABDABA_CHECK_NEAR(ListenerGain(Blocked, Speaker, 1.0), 0.0, 1e-9);

	FVoicePeer Shadow = Speaker;
	Shadow.bShadowMuted = true;
	DABDABA_CHECK_NEAR(ListenerGain(Listener, Shadow, 1.0), 0.0, 1e-9);

	// The shadow-muted player still sees themselves talking, but no audio is sent.
	const FTransmitDecision D = DecideTransmit(EVoiceAvailability::Available, true, true, false, true);
	DABDABA_CHECK(D.bShowTalking);
	DABDABA_CHECK(!D.bSendAudio);

	FVoiceListener Quiet = Listener;
	Quiet.VoiceVolume = 0.5;
	DABDABA_CHECK_NEAR(ListenerGain(Quiet, Speaker, 1.0), 0.5, 1e-9);
}

DABDABA_TEST(VoiceRules, PushToTalkIsTheDefaultPath)
{
	DABDABA_CHECK(!DecideTransmit(EVoiceAvailability::Available, true, false, true, false).bSendAudio);  // voice detected, PTT not held
	DABDABA_CHECK(DecideTransmit(EVoiceAvailability::Available, true, true, false, false).bSendAudio);
	DABDABA_CHECK(DecideTransmit(EVoiceAvailability::Available, false, false, true, false).bSendAudio);  // open mic
	DABDABA_CHECK(!DecideTransmit(EVoiceAvailability::NotVerifiedAdult, true, true, true, false).bShowTalking);
}

DABDABA_TEST(VoiceRules, Ducking)
{
	DABDABA_CHECK_NEAR(TargetDuckVolume(true), 0.35, 1e-9);
	DABDABA_CHECK_NEAR(TargetDuckVolume(false), 1.0, 1e-9);
	// Attack takes 0.15 s from full to ducked.
	double V = 1.0;
	V = StepDuckVolume(V, 0.35, 0.075);
	DABDABA_CHECK_NEAR(V, 0.675, 1e-9);
	V = StepDuckVolume(V, 0.35, 1.0);
	DABDABA_CHECK_NEAR(V, 0.35, 1e-9);
	// Release is slower.
	V = StepDuckVolume(V, 1.0, 0.4);
	DABDABA_CHECK_NEAR(V, 0.675, 1e-9);
	DABDABA_CHECK_NEAR(StepDuckVolume(V, 1.0, 0.0), V, 1e-12);
}
