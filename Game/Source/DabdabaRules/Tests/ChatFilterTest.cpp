// Copyright DABDABA. All rights reserved.

#include "DabdabaTest.h"
#include "Rules/ChatChannels.h"
#include "Rules/ChatFilter.h"

using namespace dabdaba::rules;

namespace
{
	FChatFilter MakeFilter()
	{
		FChatFilter Filter;
		Filter.AddDefaultTerms();
		return Filter;
	}

	bool IsMasked(const FChatFilter& Filter, const char* Text)
	{
		const FChatFilterResult R = Filter.Check(Text, true);
		return R.ProfanityHits + R.SlurHits > 0;
	}
}

DABDABA_TEST(ChatFilter, Utf8RoundTrip)
{
	const std::string Hindi = "\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87 \xF0\x9F\x99\x8F"; // namaste + emoji
	DABDABA_CHECK(EncodeUtf8(DecodeUtf8(Hindi)) == Hindi);
	// A truncated sequence becomes U+FFFD instead of reading past the end.
	const std::u32string Broken = DecodeUtf8(std::string("ab\xE0\xA4", 4));
	DABDABA_CHECK_EQ(Broken.size(), static_cast<std::size_t>(3));
	DABDABA_CHECK(Broken[2] == 0xFFFD);
}

DABDABA_TEST(ChatFilter, NormalisesLeetAndHinglishSpelling)
{
	DABDABA_CHECK_EQ(NormaliseChatText("CH00TIYA"), std::string("chutia"));
	DABDABA_CHECK_EQ(NormaliseChatText("chootiya"), std::string("chutia"));
	DABDABA_CHECK_EQ(NormaliseChatText("bh3nch0d"), std::string("benchod"));
	DABDABA_CHECK_EQ(NormaliseChatText("f.u.c.k"), std::string("fuk"));
	DABDABA_CHECK_EQ(NormaliseChatText("fuuuuuck!!!"), std::string("fuk"));
	DABDABA_CHECK_EQ(NormaliseChatText("Phone wala"), std::string("fone vala"));
	// Numbers stay numbers: leetspeak only applies to words that contain a letter.
	DABDABA_CHECK_EQ(NormaliseChatText("Rs 100 only"), std::string("rs 100 onli"));
	// Zero-width characters and accents are stripped.
	DABDABA_CHECK_EQ(NormaliseChatText("f\xE2\x80\x8Buck"), std::string("fuk"));
	DABDABA_CHECK_EQ(NormaliseChatText("\xC3\x89L\xC3\x89VE"), std::string("eleve"));
}

DABDABA_TEST(ChatFilter, NormalisesDevanagari)
{
	// bhosadi with a precomposed nukta letter and with a separate nukta mark normalise to the same key.
	const std::string Precomposed = "\xE0\xA4\xAD\xE0\xA5\x8B\xE0\xA4\xB8\xE0\xA5\x9C\xE0\xA5\x80";
	const std::string Combining = "\xE0\xA4\xAD\xE0\xA5\x8B\xE0\xA4\xB8\xE0\xA4\xA1\xE0\xA4\xBC\xE0\xA5\x80";
	DABDABA_CHECK(NormaliseChatText(Precomposed) == NormaliseChatText(Combining));
	// Long and short vowel signs fold together.
	DABDABA_CHECK(NormaliseChatText("\xE0\xA4\x9A\xE0\xA5\x82\xE0\xA4\xA4") == NormaliseChatText("\xE0\xA4\x9A\xE0\xA5\x81\xE0\xA4\xA4"));
}

DABDABA_TEST(ChatFilter, MasksProfanityInAllThreeLanguages)
{
	const FChatFilter Filter = MakeFilter();
	DABDABA_CHECK(Filter.TermCount() > 40);
	DABDABA_CHECK(IsMasked(Filter, "what the fuck"));
	DABDABA_CHECK(IsMasked(Filter, "abe ch00tiya"));
	DABDABA_CHECK(IsMasked(Filter, "B H E N C H O D")); // spaced letters
	DABDABA_CHECK(IsMasked(Filter, "f u c k off"));
	DABDABA_CHECK(IsMasked(Filter, "\xE0\xA4\x9A\xE0\xA5\x82\xE0\xA4\xA4\xE0\xA4\xBF\xE0\xA4\xAF\xE0\xA4\xBE")); // Devanagari chutiya
	DABDABA_CHECK(IsMasked(Filter, "\xE0\xA4\xAD\xE0\xA5\x8B\xE0\xA4\xB8\xE0\xA4\xA1\xE0\xA4\xBC\xE0\xA5\x80 \xE0\xA4\x95\xE0\xA5\x87"));
	DABDABA_CHECK(IsMasked(Filter, "gaandu"));
	DABDABA_CHECK(IsMasked(Filter, "a$$hole"));

	const FChatFilterResult R = Filter.Check("chal be gandu, chai pi", true);
	DABDABA_CHECK(!R.bBlocked);
	DABDABA_CHECK_EQ(R.ProfanityHits, 1);
	DABDABA_CHECK_EQ(R.Text, std::string("chal be *****, chai pi"));
}

DABDABA_TEST(ChatFilter, AvoidsCommonFalsePositives)
{
	const FChatFilter Filter = MakeFilter();
	DABDABA_CHECK(!IsMasked(Filter, "Scunthorpe class assistant"));
	DABDABA_CHECK(!IsMasked(Filter, "chutney with vada pav"));
	DABDABA_CHECK(!IsMasked(Filter, "Gandhi maidan rally"));
	DABDABA_CHECK(!IsMasked(Filter, "Randhir and Kamini are at the dhaba"));
	DABDABA_CHECK(!IsMasked(Filter, "Dikshit sir ka 500 BC lecture"));
	DABDABA_CHECK(!IsMasked(Filter, "shanta tai ki mess"));
}

DABDABA_TEST(ChatFilter, SlursAreBlockedEvenWithProfanityOff)
{
	const FChatFilter Filter = MakeFilter();
	const FChatFilterResult Slur = Filter.Check("you r3tard", false);
	DABDABA_CHECK(Slur.bBlocked);
	DABDABA_CHECK_EQ(Slur.SlurHits, 1);
	DABDABA_CHECK_EQ(Slur.Text, std::string("you ******"));

	const FChatFilterResult Hindi = Filter.Check("\xE0\xA4\xB0\xE0\xA4\x82\xE0\xA4\xA1\xE0\xA5\x80", false);
	DABDABA_CHECK(Hindi.bBlocked);

	// Profanity with the reader's filter off passes through unchanged.
	const FChatFilterResult Off = Filter.Check("oh shit", false);
	DABDABA_CHECK(!Off.bBlocked);
	DABDABA_CHECK_EQ(Off.ProfanityHits, 1);
	DABDABA_CHECK_EQ(Off.Text, std::string("oh shit"));
}

DABDABA_TEST(ChatFilter, ExtraTermsFromRemoteConfig)
{
	FChatFilter Filter;
	Filter.AddTerm("Ghanta", EChatTermSeverity::Profanity, EChatTermMatch::Word);
	Filter.AddTerm("ghanta", EChatTermSeverity::Slur, EChatTermMatch::Word); // same term, higher severity wins
	Filter.AddTerm("", EChatTermSeverity::Slur, EChatTermMatch::Word);
	DABDABA_CHECK_EQ(Filter.TermCount(), static_cast<std::size_t>(1));
	DABDABA_CHECK(Filter.Check("GHAANTAA", false).bBlocked);
}

DABDABA_TEST(ChatChannels, RoomNames)
{
	DABDABA_CHECK_EQ(CityRoomName("Mumbai-1"), std::string("city.mumbai-1"));
	DABDABA_CHECK_EQ(ZoneRoomName("mumbai-1", "bazaar_lanes"), std::string("zone.mumbai-1.bazaar_lanes"));
	DABDABA_CHECK_EQ(SanitiseChannelPart("Sea Face!"), std::string("seaface"));
	const std::string Police = FactionRadioRoomName("police", "mumbai-1", "k1");
	DABDABA_CHECK_EQ(Police.size(), static_cast<std::size_t>(19));
	DABDABA_CHECK(Police.rfind("fr.", 0) == 0);
	DABDABA_CHECK(Police.find("police") == std::string::npos);
	DABDABA_CHECK(Police != FactionRadioRoomName("police", "mumbai-2", "k1"));
	DABDABA_CHECK(Police != FactionRadioRoomName("police", "mumbai-1", "k2"));
	DABDABA_CHECK_EQ(Fnv1a64(""), 14695981039346656037ull);
}

DABDABA_TEST(ChatChannels, PublicRadioBand)
{
	DABDABA_CHECK_EQ(RadioFrequencyToDeciMHz(104.5), 1045);
	DABDABA_CHECK_EQ(RadioFrequencyToDeciMHz(99.9), -1);
	DABDABA_CHECK_EQ(RadioFrequencyToDeciMHz(200.0), -1);
	DABDABA_CHECK_EQ(RadioFrequencyToDeciMHz(199.94), 1999);
	DABDABA_CHECK_EQ(PublicRadioRoomName("mumbai-1", 1045), std::string("radio.mumbai-1.1045"));
	DABDABA_CHECK(PublicRadioRoomName("mumbai-1", 5).empty());
	DABDABA_CHECK_EQ(FormatRadioFrequency(1045), std::string("104.5"));
}

DABDABA_TEST(ChatChannels, RateLimiter)
{
	FChatRateLimiter Limiter;
	DABDABA_CHECK(Limiter.CanSend(0, "hi", true) == EChatSendVerdict::Muted);
	DABDABA_CHECK(Limiter.CanSend(0, "   ", false) == EChatSendVerdict::Empty);
	DABDABA_CHECK(Limiter.CanSend(0, std::string(201, 'a'), false) == EChatSendVerdict::TooLong);

	Limiter.RecordSend(0, "kya haal hai");
	DABDABA_CHECK(Limiter.CanSend(1000, "KYA HAAL HAI", false) == EChatSendVerdict::Repeated);
	DABDABA_CHECK(Limiter.CanSend(31000, "kya haal hai", false) == EChatSendVerdict::Ok);

	for (int I = 1; I < 5; ++I)
	{
		Limiter.RecordSend(I * 100, "message " + std::to_string(I));
	}
	DABDABA_CHECK(Limiter.CanSend(500, "one more", false) == EChatSendVerdict::RateLimited);
	DABDABA_CHECK(Limiter.CanSend(10500, "one more", false) == EChatSendVerdict::Ok);
}
