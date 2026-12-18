// Copyright [Working title]. All rights reserved.

#include "Rules/ChatChannels.h"

#include "Rules/ChatFilter.h"

#include <cmath>
#include <cstdio>

namespace bharat::rules
{
	std::string SanitiseChannelPart(std::string_view Part)
	{
		std::string Out;
		Out.reserve(Part.size());
		for (const char Raw : Part)
		{
			char C = Raw;
			if (C >= 'A' && C <= 'Z')
			{
				C = static_cast<char>(C - 'A' + 'a');
			}
			if ((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_' || C == '-')
			{
				Out += C;
			}
		}
		if (Out.size() > 24)
		{
			Out.resize(24);
		}
		return Out;
	}

	std::string CityRoomName(std::string_view ServerId)
	{
		return "city." + SanitiseChannelPart(ServerId);
	}

	std::string ZoneRoomName(std::string_view ServerId, std::string_view ZoneId)
	{
		return "zone." + SanitiseChannelPart(ServerId) + "." + SanitiseChannelPart(ZoneId);
	}

	std::uint64_t Fnv1a64(std::string_view Data)
	{
		std::uint64_t Hash = 14695981039346656037ull;
		for (const char C : Data)
		{
			Hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(C));
			Hash *= 1099511628211ull;
		}
		return Hash;
	}

	std::string FactionRadioRoomName(std::string_view FactionId, std::string_view ServerId, std::string_view RadioKey)
	{
		std::string Material = SanitiseChannelPart(FactionId);
		Material += '|';
		Material += SanitiseChannelPart(ServerId);
		Material += '|';
		Material += RadioKey;
		char Hex[17] = {};
		std::snprintf(Hex, sizeof(Hex), "%016llx", static_cast<unsigned long long>(Fnv1a64(Material)));
		return std::string("fr.") + Hex;
	}

	int RadioFrequencyToDeciMHz(double FrequencyMHz)
	{
		if (!std::isfinite(FrequencyMHz))
		{
			return -1;
		}
		const double Tenths = std::floor(FrequencyMHz * 10.0 + 0.5);
		if (Tenths < MinRadioDeciMHz || Tenths > MaxRadioDeciMHz)
		{
			return -1;
		}
		return static_cast<int>(Tenths);
	}

	bool IsValidRadioDeciMHz(int DeciMHz)
	{
		return DeciMHz >= MinRadioDeciMHz && DeciMHz <= MaxRadioDeciMHz;
	}

	std::string PublicRadioRoomName(std::string_view ServerId, int DeciMHz)
	{
		if (!IsValidRadioDeciMHz(DeciMHz))
		{
			return std::string();
		}
		return "radio." + SanitiseChannelPart(ServerId) + "." + std::to_string(DeciMHz);
	}

	std::string FormatRadioFrequency(int DeciMHz)
	{
		return std::to_string(DeciMHz / 10) + "." + std::to_string(DeciMHz % 10);
	}

	EChatSendVerdict FChatRateLimiter::CanSend(std::int64_t NowMs, std::string_view Utf8Text, bool bTextMuted) const
	{
		if (bTextMuted)
		{
			return EChatSendVerdict::Muted;
		}
		const std::u32string Decoded = DecodeUtf8(Utf8Text);
		bool bAllSpace = true;
		for (const char32_t C : Decoded)
		{
			if (!(C == U' ' || C == U'\t' || C == U'\n' || C == U'\r' || C == 0x00A0))
			{
				bAllSpace = false;
				break;
			}
		}
		if (bAllSpace)
		{
			return EChatSendVerdict::Empty;
		}
		if (Decoded.size() > Limits.MaxCodepoints)
		{
			return EChatSendVerdict::TooLong;
		}
		int InBurst = 0;
		const std::string Key = NormaliseChatText(Utf8Text);
		for (const FSent& Sent : Recent)
		{
			if (NowMs - Sent.AtMs < Limits.BurstWindowMs)
			{
				++InBurst;
			}
			if (!Key.empty() && Sent.Key == Key && NowMs - Sent.AtMs < Limits.RepeatWindowMs)
			{
				return EChatSendVerdict::Repeated;
			}
		}
		return InBurst >= Limits.BurstMessages ? EChatSendVerdict::RateLimited : EChatSendVerdict::Ok;
	}

	void FChatRateLimiter::RecordSend(std::int64_t NowMs, std::string_view Utf8Text)
	{
		Recent.push_back({NowMs, NormaliseChatText(Utf8Text)});
		const std::int64_t Keep = Limits.BurstWindowMs > Limits.RepeatWindowMs ? Limits.BurstWindowMs : Limits.RepeatWindowMs;
		while (!Recent.empty() && NowMs - Recent.front().AtMs >= Keep)
		{
			Recent.pop_front();
		}
	}
}
