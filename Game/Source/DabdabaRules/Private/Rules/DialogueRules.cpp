// Copyright DABDABA. All rights reserved.

#include "Rules/DialogueRules.h"

#include "Rules/RulesCommon.h"

#include <utility>

namespace dabdaba::rules::story
{
	std::string VariantKey(const std::string& Key, EGrammar Grammar)
	{
		return Key + (Grammar == EGrammar::Feminine ? ".F" : ".M");
	}

	FPersonName SplitName(const std::string& FullName)
	{
		const std::size_t Space = FullName.find(' ');
		if (Space == std::string::npos)
		{
			return {FullName, std::string()};
		}
		return {FullName.substr(0, Space), FullName.substr(Space + 1)};
	}

	std::string FillLine(const std::string& Text, const std::string& FullName)
	{
		const std::pair<std::string, std::string> Slots[] = {{"{name}", SplitName(FullName).First}, {"{full_name}", FullName}};
		std::string Out;
		for (std::size_t At = 0; At < Text.size();)
		{
			bool bFilled = false;
			for (const auto& Slot : Slots)
			{
				if (Text.compare(At, Slot.first.size(), Slot.first) == 0)
				{
					// The name is copied, never scanned again, so a name with braces in it cannot loop.
					Out += Slot.second;
					At += Slot.first.size();
					bFilled = true;
					break;
				}
			}
			if (!bFilled)
			{
				Out += Text[At++];
			}
		}
		return Out;
	}

	int CountCharacters(const std::string& Utf8)
	{
		int Count = 0;
		for (const char C : Utf8)
		{
			Count += (static_cast<unsigned char>(C) & 0xC0u) != 0x80u ? 1 : 0;
		}
		return Count;
	}

	double ReadingSeconds(const std::string& Utf8)
	{
		return Clamp(static_cast<double>(CountCharacters(Utf8)) / 15.0, 1.6, 9.0);
	}

	std::string VoicePath(const std::string& LineId, const std::string& Speaker, const std::string& HeroVoiceSet, EGrammar Grammar)
	{
		const std::string Folder = Speaker == "hero" ? HeroVoiceSet : Speaker;
		const std::string Asset = "VO_" + LineId + (Grammar == EGrammar::Feminine ? "_F" : "_M");
		return "/Game/Audio/Story/Voice/" + Folder + "/" + Asset + "." + Asset;
	}

	void FScenePlayer::Start(std::vector<FCue> InCues)
	{
		Cues = std::move(InCues);
		Index = 0;
		Elapsed = 0.0;
	}

	bool FScenePlayer::Advance(double DeltaSeconds)
	{
		if (!IsPlaying() || DeltaSeconds <= 0.0)
		{
			return false;
		}
		Elapsed += DeltaSeconds;
		bool bMoved = false;
		while (IsPlaying() && Elapsed >= Cues[Index].Seconds)
		{
			Elapsed -= Cues[Index].Seconds;
			++Index;
			bMoved = true;
		}
		return bMoved;
	}

	void FScenePlayer::HoldCurrent(double Seconds)
	{
		if (IsPlaying() && Seconds > Cues[Index].Seconds)
		{
			Cues[Index].Seconds = Seconds;
		}
	}

	bool FScenePlayer::Skip()
	{
		if (!IsPlaying())
		{
			return false;
		}
		++Index;
		Elapsed = 0.0;
		return true;
	}
}
