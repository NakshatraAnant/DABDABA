// Copyright DABDABA. All rights reserved.
//
// Story dialogue rules (docs/06_Story_campaign.md, "Voice"). Every Hindi line exists twice, because verbs change with the
// hero's gender; the voice set the player picked decides which one is used. Text lives in the DabdabaStory string table.

#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace dabdaba::rules::story
{
	enum class EGrammar : int
	{
		Masculine,
		Feminine
	};

	/** "Line.p1_arrival_01" + Feminine = "Line.p1_arrival_01.F". */
	std::string VariantKey(const std::string& Key, EGrammar Grammar);

	/** The first word of a name, and the rest. "Meera Devi Rao" = {"Meera", "Devi Rao"}. */
	struct FPersonName
	{
		std::string First;
		std::string Family;
	};
	FPersonName SplitName(const std::string& FullName);

	/** Fills {name} and {full_name}. Anything else in braces is left alone. */
	std::string FillLine(const std::string& Text, const std::string& FullName);

	/** UTF-8 characters, not bytes. */
	int CountCharacters(const std::string& Utf8);

	/** Seconds a subtitle stays when there is no recording yet: 15 characters a second, from 1.6 to 9. */
	double ReadingSeconds(const std::string& Utf8);

	/** Content path of a recording. The hero's lines use the chosen voice set; other speakers have one voice each. */
	std::string VoicePath(const std::string& LineId, const std::string& Speaker, const std::string& HeroVoiceSet, EGrammar Grammar);

	/** Plays a scene's lines one after the other. The game feeds it time; it says what to show. */
	class FScenePlayer
	{
	public:
		struct FCue
		{
			std::string LineId;
			double Seconds = 0.0;
		};

		void Start(std::vector<FCue> InCues);
		/** Moves time on. Returns true when another line (or the end) has been reached. */
		bool Advance(double DeltaSeconds);
		/** Jumps to the next line. */
		bool Skip();
		/** Keeps the current line at least this long, for a recording longer than the reading time. */
		void HoldCurrent(double Seconds);
		bool IsPlaying() const { return Index < Cues.size(); }
		const FCue* Current() const { return IsPlaying() ? &Cues[Index] : nullptr; }
		/** True once the scene has been played to its end. */
		bool IsFinished() const { return !Cues.empty() && !IsPlaying(); }

	private:
		std::vector<FCue> Cues;
		std::size_t Index = 0;
		double Elapsed = 0.0;
	};
}
