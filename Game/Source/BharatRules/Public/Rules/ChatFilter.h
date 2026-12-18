// Copyright [Working title]. All rights reserved.
//
// Text chat filter for Hindi, English and Hinglish (docs/01_Game_design.md, "Safety and moderation": slurs blocked,
// other profanity optional). The same normalisation runs on the phone (pre-check before sending, masking on receipt)
// and must be mirrored by the Nakama before-hook so a modified client cannot get around it (DECISIONS.md D-601).

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace bharat::rules
{
	enum class EChatTermSeverity : int
	{
		/** Masked only when the reader keeps the profanity filter on (default on). */
		Profanity,
		/** Never delivered: the sender's message is refused. */
		Slur
	};

	enum class EChatTermMatch : int
	{
		/** The normalised word equals the term. For short terms that are parts of innocent words ("ass" in "class"). */
		Word,
		/** The normalised word starts with the term ("chutiya", "chutiye", "chutiyapa"). */
		Prefix,
		/** The term appears anywhere in the word. Only for long, distinctive terms. */
		Contains
	};

	/** UTF-8 helpers. Invalid sequences decode to U+FFFD so a broken message never crashes the filter. */
	std::u32string DecodeUtf8(std::string_view Utf8);
	std::string EncodeUtf8(std::u32string_view Text);

	/**
	 * Normalises one word to its matching key:
	 * lower case, accents and full-width forms folded, zero-width and combining marks removed, leetspeak mapped
	 * (only in words that contain a letter, so "100" stays a number), in-word separators dropped (f.u.c.k),
	 * Hinglish spelling folded (ph>f, ck>k, q>k, w>v, z>j, oo>u, ee>i, y>i, bh/dh/gh/jh/kh>b/d/g/j/k),
	 * Devanagari nukta, chandrabindu and long vowel signs folded, then repeated letters collapsed (fuuuck).
	 */
	std::u32string NormaliseChatWord(std::u32string_view Word);

	/** Normalises a whole message word by word and joins the keys with single spaces. Used by tests and the server. */
	std::string NormaliseChatText(std::string_view Utf8);

	struct FChatFilterResult
	{
		/** True when the message contains a slur and must not be sent. */
		bool bBlocked = false;
		int SlurHits = 0;
		int ProfanityHits = 0;
		/** The message with slurs always masked and profanity masked when requested. */
		std::string Text;
	};

	class FChatFilter
	{
	public:
		/** Adds a term written in plain spelling; it is normalised the same way as messages. Empty terms are ignored. */
		void AddTerm(std::string_view Utf8Term, EChatTermSeverity Severity, EChatTermMatch Match);

		/** Built-in list for Hindi, English and Hinglish. Moderators extend it through remote config. */
		void AddDefaultTerms();

		FChatFilterResult Check(std::string_view Utf8, bool bMaskProfanity) const;

		std::size_t TermCount() const { return Terms.size(); }

	private:
		struct FTerm
		{
			std::u32string Key;
			EChatTermSeverity Severity = EChatTermSeverity::Profanity;
			EChatTermMatch Match = EChatTermMatch::Word;
		};

		/** Returns the worst severity matched by a normalised word, or -1 when clean. */
		int MatchWord(const std::u32string& Key) const;

		std::vector<FTerm> Terms;
	};
}
