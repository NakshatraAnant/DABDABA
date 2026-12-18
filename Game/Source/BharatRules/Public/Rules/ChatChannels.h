// Copyright [Working title]. All rights reserved.
//
// Chat channel naming, public radio frequencies and the client-side send limits (docs/01_Game_design.md, "Radio";
// DECISIONS.md D-602). Nakama room names are built here so the client and the server hook agree on them.

#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

namespace bharat::rules
{
	enum class EChatChannelKind : int
	{
		/** Whole city server, no proximity. */
		City,
		/** Everyone in the same zone of the city (Bazaar Lanes, Sea Face, ...). */
		Zone,
		/** A player crew (a Nakama group). */
		Crew,
		/** A faction's encrypted radio. */
		FactionRadio,
		/** A public radio frequency; needs a radio item. */
		PublicRadio,
		/** One-to-one messages from the phone. */
		Direct
	};

	/** Keeps only [a-z0-9_-] (lower-cased); Nakama room names must be short and predictable. */
	std::string SanitiseChannelPart(std::string_view Part);

	std::string CityRoomName(std::string_view ServerId);
	std::string ZoneRoomName(std::string_view ServerId, std::string_view ZoneId);

	/** 64-bit FNV-1a; used for opaque channel ids. Exposed for tests. */
	std::uint64_t Fnv1a64(std::string_view Data);

	/**
	 * Faction radio room: "fr." + 16 hex digits of a keyed hash of faction and server. The id reveals nothing about
	 * which faction it belongs to, and the Nakama join hook still checks membership before letting anyone in.
	 */
	std::string FactionRadioRoomName(std::string_view FactionId, std::string_view ServerId, std::string_view RadioKey);

	/** Public radio band: 100.0 to 199.9 MHz in 0.1 MHz steps, stored as tenths of a MHz (1000..1999). */
	constexpr int MinRadioDeciMHz = 1000;
	constexpr int MaxRadioDeciMHz = 1999;

	/** Rounds a frequency in MHz to tenths; returns -1 when it is outside the public band. */
	int RadioFrequencyToDeciMHz(double FrequencyMHz);
	bool IsValidRadioDeciMHz(int DeciMHz);
	std::string PublicRadioRoomName(std::string_view ServerId, int DeciMHz);

	/** Display form, "104.5". */
	std::string FormatRadioFrequency(int DeciMHz);

	struct FChatLimits
	{
		std::size_t MaxCodepoints = 200;
		int BurstMessages = 5;
		std::int64_t BurstWindowMs = 10000;
		std::int64_t RepeatWindowMs = 30000;
	};

	enum class EChatSendVerdict : int
	{
		Ok,
		Empty,
		TooLong,
		RateLimited,
		Repeated,
		Muted
	};

	/**
	 * Client-side flood control: at most BurstMessages per BurstWindowMs, and the same normalised text not twice
	 * inside RepeatWindowMs. The server applies its own limits; this only spares the player a rejected message.
	 */
	class FChatRateLimiter
	{
	public:
		explicit FChatRateLimiter(const FChatLimits& InLimits = {}) : Limits(InLimits) {}

		EChatSendVerdict CanSend(std::int64_t NowMs, std::string_view Utf8Text, bool bTextMuted) const;
		void RecordSend(std::int64_t NowMs, std::string_view Utf8Text);

		const FChatLimits& GetLimits() const { return Limits; }

	private:
		struct FSent
		{
			std::int64_t AtMs = 0;
			std::string Key;
		};

		FChatLimits Limits;
		std::deque<FSent> Recent;
	};
}
