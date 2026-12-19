// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/EmoteRules.h"

using namespace dabdaba::rules;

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

DABDABA_TEST(EmoteRules, SlotValidation)
{
	std::vector<std::string> Loadout = DefaultEmoteLoadout(Defs());
	DABDABA_CHECK_EQ(Loadout.size(), static_cast<std::size_t>(40));
	DABDABA_CHECK_EQ(Loadout[0], std::string("emote_namaste"));
	DABDABA_CHECK_EQ(Loadout[1], std::string("emote_head_wobble"));
	DABDABA_CHECK(Loadout[2].empty());

	const std::set<std::string> Owned{"emote_dance_bhangra"};
	DABDABA_CHECK(ValidateEmoteSlot(2, "emote_dance_bhangra", Loadout, Defs(), Owned) == EEmoteSlotError::Ok);
	DABDABA_CHECK(ValidateEmoteSlot(2, "emote_cover_drive", Loadout, Defs(), Owned) == EEmoteSlotError::NotOwned);
	DABDABA_CHECK(ValidateEmoteSlot(2, "emote_moonwalk", Loadout, Defs(), Owned) == EEmoteSlotError::UnknownEmote);
	DABDABA_CHECK(ValidateEmoteSlot(2, "emote_namaste", Loadout, Defs(), Owned) == EEmoteSlotError::Duplicate);
	DABDABA_CHECK(ValidateEmoteSlot(0, "emote_namaste", Loadout, Defs(), Owned) == EEmoteSlotError::Ok); // same slot
	DABDABA_CHECK(ValidateEmoteSlot(40, "emote_namaste", Loadout, Defs(), Owned) == EEmoteSlotError::SlotOutOfRange);
	DABDABA_CHECK(ValidateEmoteSlot(-1, "", Loadout, Defs(), Owned) == EEmoteSlotError::SlotOutOfRange);
	DABDABA_CHECK(ValidateEmoteSlot(39, "", Loadout, Defs(), Owned) == EEmoteSlotError::Ok);
}

DABDABA_TEST(EmoteRules, SanitiseLoadout)
{
	const std::vector<std::string> Saved{"emote_namaste", "emote_namaste", "emote_cover_drive", "ghost", "emote_dance_bhangra"};
	const std::vector<std::string> Clean = SanitiseEmoteLoadout(Saved, Defs(), {"emote_dance_bhangra"});
	DABDABA_CHECK_EQ(Clean.size(), static_cast<std::size_t>(40));
	DABDABA_CHECK_EQ(Clean[0], std::string("emote_namaste"));
	DABDABA_CHECK(Clean[1].empty()); // duplicate
	DABDABA_CHECK(Clean[2].empty()); // not owned (refunded or never bought)
	DABDABA_CHECK(Clean[3].empty()); // removed from the table
	DABDABA_CHECK_EQ(Clean[4], std::string("emote_dance_bhangra"));
}

DABDABA_TEST(EmoteRules, PlaybackContext)
{
	FEmoteContext Context;
	Context.NowSeconds = 100.0;
	DABDABA_CHECK(CanPlayEmote("emote_namaste", Defs(), {}, Context) == EEmotePlayError::Ok);
	DABDABA_CHECK(CanPlayEmote("emote_dance_bhangra", Defs(), {}, Context) == EEmotePlayError::NotOwned);
	DABDABA_CHECK(CanPlayEmote("nope", Defs(), {}, Context) == EEmotePlayError::UnknownEmote);

	FEmoteContext Riding = Context;
	Riding.bInVehicle = true;
	DABDABA_CHECK(CanPlayEmote("emote_head_wobble", Defs(), {}, Riding) == EEmotePlayError::Ok);
	DABDABA_CHECK(CanPlayEmote("emote_dance_bhangra", Defs(), {"emote_dance_bhangra"}, Riding) == EEmotePlayError::InVehicle);

	FEmoteContext Downed = Context;
	Downed.bDowned = true;
	DABDABA_CHECK(CanPlayEmote("emote_namaste", Defs(), {}, Downed) == EEmotePlayError::Downed);

	FEmoteContext Spam = Context;
	Spam.LastEmoteStartSeconds = 99.5;
	DABDABA_CHECK(CanPlayEmote("emote_namaste", Defs(), {}, Spam) == EEmotePlayError::Cooldown);
}
