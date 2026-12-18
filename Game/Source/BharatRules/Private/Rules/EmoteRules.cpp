// Copyright [Working title]. All rights reserved.

#include "Rules/EmoteRules.h"

namespace bharat::rules
{
	const FEmoteDef* FindEmote(const std::string& Id, const std::vector<FEmoteDef>& Defs)
	{
		for (const FEmoteDef& Def : Defs)
		{
			if (Def.Id == Id)
			{
				return &Def;
			}
		}
		return nullptr;
	}

	bool OwnsEmote(const FEmoteDef& Def, const std::set<std::string>& OwnedCosmetics)
	{
		return Def.bDefaultOwned || OwnedCosmetics.count(Def.Id) > 0;
	}

	EEmoteSlotError ValidateEmoteSlot(int SlotIndex, const std::string& EmoteId, const std::vector<std::string>& Loadout,
		const std::vector<FEmoteDef>& Defs, const std::set<std::string>& OwnedCosmetics)
	{
		if (SlotIndex < 0 || SlotIndex >= EmoteWheelSlots)
		{
			return EEmoteSlotError::SlotOutOfRange;
		}
		if (EmoteId.empty())
		{
			return EEmoteSlotError::Ok;
		}
		const FEmoteDef* Def = FindEmote(EmoteId, Defs);
		if (!Def)
		{
			return EEmoteSlotError::UnknownEmote;
		}
		if (!OwnsEmote(*Def, OwnedCosmetics))
		{
			return EEmoteSlotError::NotOwned;
		}
		for (std::size_t I = 0; I < Loadout.size(); ++I)
		{
			if (static_cast<int>(I) != SlotIndex && Loadout[I] == EmoteId)
			{
				return EEmoteSlotError::Duplicate;
			}
		}
		return EEmoteSlotError::Ok;
	}

	std::vector<std::string> SanitiseEmoteLoadout(const std::vector<std::string>& Loadout, const std::vector<FEmoteDef>& Defs,
		const std::set<std::string>& OwnedCosmetics)
	{
		std::vector<std::string> Out(EmoteWheelSlots);
		std::set<std::string> Seen;
		for (std::size_t I = 0; I < Loadout.size() && I < Out.size(); ++I)
		{
			const std::string& Id = Loadout[I];
			const FEmoteDef* Def = Id.empty() ? nullptr : FindEmote(Id, Defs);
			if (Def && OwnsEmote(*Def, OwnedCosmetics) && Seen.insert(Id).second)
			{
				Out[I] = Id;
			}
		}
		return Out;
	}

	std::vector<std::string> DefaultEmoteLoadout(const std::vector<FEmoteDef>& Defs)
	{
		std::vector<std::string> Out(EmoteWheelSlots);
		std::size_t Next = 0;
		for (const FEmoteDef& Def : Defs)
		{
			if (Def.bDefaultOwned && Next < Out.size())
			{
				Out[Next++] = Def.Id;
			}
		}
		return Out;
	}

	EEmotePlayError CanPlayEmote(const std::string& EmoteId, const std::vector<FEmoteDef>& Defs, const std::set<std::string>& OwnedCosmetics,
		const FEmoteContext& Context)
	{
		const FEmoteDef* Def = FindEmote(EmoteId, Defs);
		if (!Def)
		{
			return EEmotePlayError::UnknownEmote;
		}
		if (!OwnsEmote(*Def, OwnedCosmetics))
		{
			return EEmotePlayError::NotOwned;
		}
		if (Context.bDowned)
		{
			return EEmotePlayError::Downed;
		}
		if (Context.bInVehicle && !Def->bAllowedInVehicle)
		{
			return EEmotePlayError::InVehicle;
		}
		if (Context.NowSeconds - Context.LastEmoteStartSeconds < Context.CooldownSeconds)
		{
			return EEmotePlayError::Cooldown;
		}
		return EEmotePlayError::Ok;
	}
}
