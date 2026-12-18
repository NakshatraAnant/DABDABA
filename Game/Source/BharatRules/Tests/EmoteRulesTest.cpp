// Copyright [Working title]. All rights reserved.

#include "BharatTest.h"
#include "Rules/EmoteRules.h"

using namespace bharat::rules;

namespace
{
	std::vector<FEmoteDef> Defs()
	{
		return {
			{"emote_namaste", true, true, 2.0, false},
			{"emote_head_wobble", true, true, 2.0, false},
			{"emote_dance_bhangra", false, false, 6.0, true},
			{"emote_cover_drive", false, false, 2.5, false},
		};
	}
}

BHARAT_TEST(EmoteRules, SlotValidation)
{
	std::vector<std::string> Loadout = DefaultEmoteLoadout(Defs());
	BHARAT_CHECK_EQ(Loadout.size(), static_cast<std::size_t>(40));
	BHARAT_CHECK_EQ(Loadout[0], std::string("emote_namaste"));
	BHARAT_CHECK_EQ(Loadout[1], std::string("emote_head_wobble"));
	BHARAT_CHECK(Loadout[2].empty());

	const std::set<std::string> Owned{"emote_dance_bhangra"};
	BHARAT_CHECK(ValidateEmoteSlot(2, "emote_dance_bhangra", Loadout, Defs(), Owned) == EEmoteSlotError::Ok);
	BHARAT_CHECK(ValidateEmoteSlot(2, "emote_cover_drive", Loadout, Defs(), Owned) == EEmoteSlotError::NotOwned);
	BHARAT_CHECK(ValidateEmoteSlot(2, "emote_moonwalk", Loadout, Defs(), Owned) == EEmoteSlotError::UnknownEmote);
	BHARAT_CHECK(ValidateEmoteSlot(2, "emote_namaste", Loadout, Defs(), Owned) == EEmoteSlotError::Duplicate);
	BHARAT_CHECK(ValidateEmoteSlot(0, "emote_namaste", Loadout, Defs(), Owned) == EEmoteSlotError::Ok); // same slot
	BHARAT_CHECK(ValidateEmoteSlot(40, "emote_namaste", Loadout, Defs(), Owned) == EEmoteSlotError::SlotOutOfRange);
	BHARAT_CHECK(ValidateEmoteSlot(-1, "", Loadout, Defs(), Owned) == EEmoteSlotError::SlotOutOfRange);
	BHARAT_CHECK(ValidateEmoteSlot(39, "", Loadout, Defs(), Owned) == EEmoteSlotError::Ok);
}

BHARAT_TEST(EmoteRules, SanitiseLoadout)
{
	const std::vector<std::string> Saved{"emote_namaste", "emote_namaste", "emote_cover_drive", "ghost", "emote_dance_bhangra"};
	const std::vector<std::string> Clean = SanitiseEmoteLoadout(Saved, Defs(), {"emote_dance_bhangra"});
	BHARAT_CHECK_EQ(Clean.size(), static_cast<std::size_t>(40));
	BHARAT_CHECK_EQ(Clean[0], std::string("emote_namaste"));
	BHARAT_CHECK(Clean[1].empty()); // duplicate
	BHARAT_CHECK(Clean[2].empty()); // not owned (refunded or never bought)
	BHARAT_CHECK(Clean[3].empty()); // removed from the table
	BHARAT_CHECK_EQ(Clean[4], std::string("emote_dance_bhangra"));
}

BHARAT_TEST(EmoteRules, PlaybackContext)
{
	FEmoteContext Context;
	Context.NowSeconds = 100.0;
	BHARAT_CHECK(CanPlayEmote("emote_namaste", Defs(), {}, Context) == EEmotePlayError::Ok);
	BHARAT_CHECK(CanPlayEmote("emote_dance_bhangra", Defs(), {}, Context) == EEmotePlayError::NotOwned);
	BHARAT_CHECK(CanPlayEmote("nope", Defs(), {}, Context) == EEmotePlayError::UnknownEmote);

	FEmoteContext Riding = Context;
	Riding.bInVehicle = true;
	BHARAT_CHECK(CanPlayEmote("emote_head_wobble", Defs(), {}, Riding) == EEmotePlayError::Ok);
	BHARAT_CHECK(CanPlayEmote("emote_dance_bhangra", Defs(), {"emote_dance_bhangra"}, Riding) == EEmotePlayError::InVehicle);

	FEmoteContext Downed = Context;
	Downed.bDowned = true;
	BHARAT_CHECK(CanPlayEmote("emote_namaste", Defs(), {}, Downed) == EEmotePlayError::Downed);

	FEmoteContext Spam = Context;
	Spam.LastEmoteStartSeconds = 99.5;
	BHARAT_CHECK(CanPlayEmote("emote_namaste", Defs(), {}, Spam) == EEmotePlayError::Cooldown);
}
