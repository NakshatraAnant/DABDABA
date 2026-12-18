// Copyright [Working title]. All rights reserved.
//
// Emote wheel and emote playback rules (docs/01_Game_design.md, "Emotes and animations": 40 at launch;
// data/tables/emotes.json). The wheel has 40 slots on 5 pages of 8.

#pragma once

#include <set>
#include <string>
#include <vector>

namespace bharat::rules
{
	constexpr int EmoteWheelSlots = 40;
	constexpr int EmoteWheelSlotsPerPage = 8;

	struct FEmoteDef
	{
		std::string Id;
		/** Owned by every player; otherwise it must be in the player's owned cosmetics. */
		bool bDefaultOwned = true;
		bool bAllowedInVehicle = false;
		double DurationSeconds = 3.0;
		bool bLoop = false;
	};

	enum class EEmoteSlotError : int
	{
		Ok,
		SlotOutOfRange,
		UnknownEmote,
		NotOwned,
		Duplicate
	};

	const FEmoteDef* FindEmote(const std::string& Id, const std::vector<FEmoteDef>& Defs);
	bool OwnsEmote(const FEmoteDef& Def, const std::set<std::string>& OwnedCosmetics);

	/** Checks putting EmoteId into SlotIndex of Loadout (an empty id clears the slot and is always fine). */
	EEmoteSlotError ValidateEmoteSlot(int SlotIndex, const std::string& EmoteId, const std::vector<std::string>& Loadout,
		const std::vector<FEmoteDef>& Defs, const std::set<std::string>& OwnedCosmetics);

	/** Returns a loadout of exactly 40 slots with unknown, unowned and duplicate entries cleared. */
	std::vector<std::string> SanitiseEmoteLoadout(const std::vector<std::string>& Loadout, const std::vector<FEmoteDef>& Defs,
		const std::set<std::string>& OwnedCosmetics);

	/** Default wheel: every default-owned emote in table order, then empty slots. */
	std::vector<std::string> DefaultEmoteLoadout(const std::vector<FEmoteDef>& Defs);

	enum class EEmotePlayError : int
	{
		Ok,
		UnknownEmote,
		NotOwned,
		InVehicle,
		Downed,
		Cooldown
	};

	struct FEmoteContext
	{
		bool bInVehicle = false;
		bool bDowned = false;
		double NowSeconds = 0.0;
		/** When the last emote may be replaced; a new emote before this is refused (spam guard). */
		double LastEmoteStartSeconds = -1e9;
		double CooldownSeconds = 1.5;
	};

	EEmotePlayError CanPlayEmote(const std::string& EmoteId, const std::vector<FEmoteDef>& Defs, const std::set<std::string>& OwnedCosmetics,
		const FEmoteContext& Context);
}
