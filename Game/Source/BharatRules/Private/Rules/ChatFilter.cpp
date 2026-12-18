// Copyright [Working title]. All rights reserved.

#include "Rules/ChatFilter.h"

#include <algorithm>

namespace bharat::rules
{
	namespace
	{
		constexpr char32_t ReplacementChar = 0xFFFD;

		bool IsAsciiLetter(char32_t C) { return C >= U'a' && C <= U'z'; }
		bool IsAsciiDigit(char32_t C) { return C >= U'0' && C <= U'9'; }

		bool IsDevanagari(char32_t C) { return C >= 0x0900 && C <= 0x097F && C != 0x0964 && C != 0x0965; }

		/** Letters of any script count as letters; symbols, digits and punctuation do not. */
		bool IsLetter(char32_t C)
		{
			if (IsAsciiLetter(C) || IsDevanagari(C))
			{
				return true;
			}
			if (C >= 0x00C0 && C <= 0x024F && C != 0x00D7 && C != 0x00F7)
			{
				return true;
			}
			return C >= 0x0370 && C != ReplacementChar && !(C >= 0x2000 && C <= 0x2BFF) && !(C >= 0x3000 && C <= 0x303F) && !(C >= 0xFE00 && C <= 0xFE0F);
		}

		bool IsWhitespace(char32_t C)
		{
			return C == U' ' || C == U'\t' || C == U'\n' || C == U'\r' || C == 0x00A0 || C == 0x3000 || C == 0x2028 || C == 0x2029 ||
				(C >= 0x2000 && C <= 0x200A);
		}

		/** Characters that end a word. In-word separators (. - _ * ') are not here: "f.u.c.k" is one word. */
		bool IsWordBreak(char32_t C)
		{
			if (IsWhitespace(C))
			{
				return true;
			}
			switch (C)
			{
			case U'?': case U',': case U';': case U':': case U'(': case U')': case U'[': case U']': case U'{': case U'}':
			case U'<': case U'>': case U'/': case U'\\': case U'"': case 0x0964: case 0x0965: case 0x2026:
				return true;
			default:
				return false;
			}
		}

		bool IsInvisible(char32_t C)
		{
			return (C >= 0x200B && C <= 0x200F) || C == 0x2060 || C == 0xFEFF || (C >= 0x0300 && C <= 0x036F) || (C >= 0xFE00 && C <= 0xFE0F);
		}

		char32_t FoldLatin1(char32_t C)
		{
			if (C >= U'A' && C <= U'Z')
			{
				return C + 32;
			}
			if (C >= 0xFF01 && C <= 0xFF5E)
			{
				const char32_t Ascii = C - 0xFEE0;
				return (Ascii >= U'A' && Ascii <= U'Z') ? Ascii + 32 : Ascii;
			}
			if (C >= 0x00C0 && C <= 0x00FF)
			{
				// Lower-case first, then strip the accent.
				const char32_t L = (C >= 0x00C0 && C <= 0x00DE && C != 0x00D7) ? C + 32 : C;
				if (L >= 0x00E0 && L <= 0x00E5) return U'a';
				if (L == 0x00E7) return U'c';
				if (L >= 0x00E8 && L <= 0x00EB) return U'e';
				if (L >= 0x00EC && L <= 0x00EF) return U'i';
				if (L == 0x00F1) return U'n';
				if ((L >= 0x00F2 && L <= 0x00F6) || L == 0x00F8) return U'o';
				if (L >= 0x00F9 && L <= 0x00FC) return U'u';
				if (L == 0x00FD || L == 0x00FF) return U'y';
				return L;
			}
			return C;
		}

		/** Devanagari spelling variants that look or sound the same in chat. Returns 0 to drop the code point. */
		char32_t FoldDevanagari(char32_t C)
		{
			switch (C)
			{
			case 0x093C: return 0;       // nukta
			case 0x0903: return 0;       // visarga
			case 0x0901: return 0x0902;  // chandrabindu -> anusvara
			case 0x0958: return 0x0915;  // qa -> ka
			case 0x0959: return 0x0916;  // khha -> kha
			case 0x095A: return 0x0917;  // ghha -> ga
			case 0x095B: return 0x091C;  // za -> ja
			case 0x095C: return 0x0921;  // dddha -> dda
			case 0x095D: return 0x0922;  // rha -> ddha
			case 0x095E: return 0x092B;  // fa -> pha
			case 0x095F: return 0x092F;  // yya -> ya
			case 0x0929: return 0x0928;  // nnna -> na
			case 0x0931: return 0x0930;  // rra -> ra
			case 0x0934: return 0x0933;  // llla -> lla
			case 0x0940: return 0x093F;  // long i sign -> short i sign
			case 0x0942: return 0x0941;  // long u sign -> short u sign
			case 0x0908: return 0x0907;  // independent long i -> i
			case 0x090A: return 0x0909;  // independent long u -> u
			default: return C;
			}
		}

		bool IsInWordSeparator(char32_t C)
		{
			switch (C)
			{
			case U'.': case U'-': case U'_': case U'*': case U'\'': case U'`': case U'~': case U'^': case U'+': case U'#': case U'=':
			case 0x2019: case 0x2018: case 0x00B7:
				return true;
			default:
				return false;
			}
		}

		char32_t Leet(char32_t C)
		{
			switch (C)
			{
			case U'0': return U'o';
			case U'1': return U'i';
			case U'3': return U'e';
			case U'4': return U'a';
			case U'5': return U's';
			case U'7': return U't';
			case U'8': return U'b';
			case U'9': return U'g';
			case U'@': return U'a';
			case U'$': return U's';
			case U'!': return U'i';
			case U'|': return U'i';
			case 0x20AC: return U'e';
			default: return C;
			}
		}

		/** Folds Hinglish spelling variants in one left-to-right pass, longest rule first. */
		std::u32string FoldHinglish(const std::u32string& In)
		{
			std::u32string Out;
			Out.reserve(In.size());
			const std::size_t N = In.size();
			for (std::size_t I = 0; I < N; ++I)
			{
				const char32_t C = In[I];
				const char32_t Next = I + 1 < N ? In[I + 1] : 0;
				if (C == U'c' && Next == U'h' && I + 2 < N && In[I + 2] == U'h')
				{
					Out += U"ch";
					I += 2;
					continue;
				}
				if (C == U'p' && Next == U'h') { Out += U'f'; ++I; continue; }
				if (C == U'c' && Next == U'k') { Out += U'k'; ++I; continue; }
				if (C == U'o' && Next == U'o') { Out += U'u'; ++I; continue; }
				if (C == U'e' && Next == U'e') { Out += U'i'; ++I; continue; }
				if ((C == U'b' || C == U'd' || C == U'g' || C == U'j' || C == U'k') && Next == U'h') { Out += C; ++I; continue; }
				switch (C)
				{
				case U'q': Out += U'k'; break;
				case U'w': Out += U'v'; break;
				case U'z': Out += U'j'; break;
				case U'y': Out += U'i'; break;
				default: Out += C; break;
				}
			}
			return Out;
		}

		std::u32string CollapseRepeats(const std::u32string& In)
		{
			std::u32string Out;
			Out.reserve(In.size());
			for (const char32_t C : In)
			{
				if (Out.empty() || Out.back() != C || IsAsciiDigit(C))
				{
					Out += C;
				}
			}
			return Out;
		}

		struct FWord
		{
			std::size_t Begin = 0; // first code point of the word core (leading symbols excluded)
			std::size_t End = 0;   // one past the last code point of the core
		};

		/** Splits a message into words and trims symbols that only decorate a word ("fuck!!!" -> core "fuck"). */
		std::vector<FWord> SplitWords(const std::u32string& Text)
		{
			std::vector<FWord> Words;
			std::size_t I = 0;
			const std::size_t N = Text.size();
			while (I < N)
			{
				while (I < N && IsWordBreak(Text[I])) ++I;
				std::size_t Begin = I;
				while (I < N && !IsWordBreak(Text[I])) ++I;
				std::size_t End = I;
				auto IsCoreChar = [&Text](std::size_t At)
				{
					const char32_t C = FoldLatin1(Text[At]);
					return IsLetter(C) || IsAsciiDigit(C) || C == U'@' || C == U'$';
				};
				while (Begin < End && !IsCoreChar(Begin)) ++Begin;
				while (End > Begin && !IsCoreChar(End - 1)) --End;
				if (End > Begin)
				{
					Words.push_back({Begin, End});
				}
			}
			return Words;
		}
	}

	std::u32string DecodeUtf8(std::string_view Utf8)
	{
		std::u32string Out;
		Out.reserve(Utf8.size());
		std::size_t I = 0;
		const std::size_t N = Utf8.size();
		while (I < N)
		{
			const unsigned char B0 = static_cast<unsigned char>(Utf8[I]);
			int Extra = 0;
			char32_t Cp = 0;
			if (B0 < 0x80) { Cp = B0; }
			else if ((B0 & 0xE0) == 0xC0) { Cp = B0 & 0x1Fu; Extra = 1; }
			else if ((B0 & 0xF0) == 0xE0) { Cp = B0 & 0x0Fu; Extra = 2; }
			else if ((B0 & 0xF8) == 0xF0) { Cp = B0 & 0x07u; Extra = 3; }
			else { Out += ReplacementChar; ++I; continue; }

			bool bValid = true;
			std::size_t Consumed = 1;
			for (int K = 1; K <= Extra; ++K)
			{
				const std::size_t At = I + static_cast<std::size_t>(K);
				if (At >= N)
				{
					bValid = false;
					break;
				}
				const unsigned char B = static_cast<unsigned char>(Utf8[At]);
				if ((B & 0xC0) != 0x80)
				{
					bValid = false;
					break;
				}
				Cp = (Cp << 6) | (B & 0x3Fu);
				++Consumed;
			}
			if (!bValid || Cp > 0x10FFFF || (Cp >= 0xD800 && Cp <= 0xDFFF))
			{
				Out += ReplacementChar;
				I += Consumed;
				continue;
			}
			Out += Cp;
			I += static_cast<std::size_t>(Extra) + 1;
		}
		return Out;
	}

	std::string EncodeUtf8(std::u32string_view Text)
	{
		std::string Out;
		Out.reserve(Text.size());
		for (char32_t Cp : Text)
		{
			if (Cp > 0x10FFFF || (Cp >= 0xD800 && Cp <= 0xDFFF))
			{
				Cp = ReplacementChar;
			}
			if (Cp < 0x80)
			{
				Out += static_cast<char>(Cp);
			}
			else if (Cp < 0x800)
			{
				Out += static_cast<char>(0xC0 | (Cp >> 6));
				Out += static_cast<char>(0x80 | (Cp & 0x3F));
			}
			else if (Cp < 0x10000)
			{
				Out += static_cast<char>(0xE0 | (Cp >> 12));
				Out += static_cast<char>(0x80 | ((Cp >> 6) & 0x3F));
				Out += static_cast<char>(0x80 | (Cp & 0x3F));
			}
			else
			{
				Out += static_cast<char>(0xF0 | (Cp >> 18));
				Out += static_cast<char>(0x80 | ((Cp >> 12) & 0x3F));
				Out += static_cast<char>(0x80 | ((Cp >> 6) & 0x3F));
				Out += static_cast<char>(0x80 | (Cp & 0x3F));
			}
		}
		return Out;
	}

	std::u32string NormaliseChatWord(std::u32string_view Word)
	{
		std::u32string Stage;
		Stage.reserve(Word.size());
		bool bHasLetter = false;
		for (const char32_t Raw : Word)
		{
			if (IsInvisible(Raw) || IsInWordSeparator(Raw))
			{
				continue;
			}
			char32_t C = FoldLatin1(Raw);
			if (IsDevanagari(C))
			{
				C = FoldDevanagari(C);
				if (C == 0)
				{
					continue;
				}
			}
			bHasLetter = bHasLetter || IsLetter(C);
			Stage += C;
		}

		std::u32string Mapped;
		Mapped.reserve(Stage.size());
		for (const char32_t C : Stage)
		{
			const char32_t M = bHasLetter ? Leet(C) : C;
			if (IsLetter(M) || IsAsciiDigit(M))
			{
				Mapped += M;
			}
		}
		return CollapseRepeats(FoldHinglish(Mapped));
	}

	std::string NormaliseChatText(std::string_view Utf8)
	{
		const std::u32string Text = DecodeUtf8(Utf8);
		std::u32string Joined;
		for (const FWord& W : SplitWords(Text))
		{
			const std::u32string Key = NormaliseChatWord(std::u32string_view(Text).substr(W.Begin, W.End - W.Begin));
			if (Key.empty())
			{
				continue;
			}
			if (!Joined.empty())
			{
				Joined += U' ';
			}
			Joined += Key;
		}
		return EncodeUtf8(Joined);
	}

	void FChatFilter::AddTerm(std::string_view Utf8Term, EChatTermSeverity Severity, EChatTermMatch Match)
	{
		std::u32string Key = NormaliseChatWord(DecodeUtf8(Utf8Term));
		if (Key.empty())
		{
			return;
		}
		for (FTerm& Existing : Terms)
		{
			if (Existing.Key == Key && Existing.Match == Match)
			{
				Existing.Severity = std::max(Existing.Severity, Severity);
				return;
			}
		}
		Terms.push_back({std::move(Key), Severity, Match});
	}

	void FChatFilter::AddDefaultTerms()
	{
		using S = EChatTermSeverity;
		using M = EChatTermMatch;
		struct FDefault
		{
			const char* Term;
			S Severity;
			M Match;
		};
		// Profanity is masked (optional per player); slurs are refused. Kept short on purpose: moderators add terms
		// through the remote-config key chat_blocklist_extra without a new build.
		static const FDefault Defaults[] = {
			// English profanity
			{"fuck", S::Profanity, M::Contains},
			{"shit", S::Profanity, M::Prefix},
			{"bitch", S::Profanity, M::Prefix},
			{"bastard", S::Profanity, M::Prefix},
			{"asshole", S::Profanity, M::Contains},
			{"dick", S::Profanity, M::Word},
			{"cunt", S::Profanity, M::Prefix},
			{"whore", S::Profanity, M::Prefix},
			{"slut", S::Profanity, M::Prefix},
			// Hinglish profanity
			{"chuti", S::Profanity, M::Prefix},
			{"chut", S::Profanity, M::Word},
			{"madarch", S::Profanity, M::Contains},
			{"maderch", S::Profanity, M::Contains},
			{"bencho", S::Profanity, M::Contains},
			{"behencho", S::Profanity, M::Contains},
			{"bosd", S::Profanity, M::Prefix},
			{"bosad", S::Profanity, M::Prefix},
			{"gandu", S::Profanity, M::Prefix},
			{"gaand", S::Profanity, M::Word},
			{"lund", S::Profanity, M::Word},
			{"lauda", S::Profanity, M::Prefix},
			{"lavda", S::Profanity, M::Prefix},
			{"harami", S::Profanity, M::Prefix},
			{"haramkhor", S::Profanity, M::Prefix},
			{"kamina", S::Profanity, M::Word},
			{"kamine", S::Profanity, M::Word},
			{"kaminey", S::Profanity, M::Word},
			{"tatti", S::Profanity, M::Word},
			{"jhatu", S::Profanity, M::Prefix},
			// Devanagari profanity
			{"\xE0\xA4\x9A\xE0\xA5\x82\xE0\xA4\xA4\xE0\xA4\xBF", S::Profanity, M::Prefix},                                  // chuti
			{"\xE0\xA4\xAE\xE0\xA4\xBE\xE0\xA4\xA6\xE0\xA4\xB0\xE0\xA4\x9A", S::Profanity, M::Contains},                    // madarch
			{"\xE0\xA4\xAC\xE0\xA4\xB9\xE0\xA4\xA8\xE0\xA4\x9A", S::Profanity, M::Contains},                                // bahanch
			{"\xE0\xA4\xAD\xE0\xA5\x87\xE0\xA4\xA8\xE0\xA4\x9A", S::Profanity, M::Contains},                                // bhench
			{"\xE0\xA4\xAD\xE0\xA5\x8B\xE0\xA4\xB8\xE0\xA4\xA1", S::Profanity, M::Prefix},                                  // bhosad
			{"\xE0\xA4\x97\xE0\xA4\xBE\xE0\xA4\x82\xE0\xA4\xA1\xE0\xA5\x82", S::Profanity, M::Prefix},                      // gaandu
			{"\xE0\xA4\xB2\xE0\xA5\x8C\xE0\xA4\xA1\xE0\xA4\xBE", S::Profanity, M::Prefix},                                  // lauda
			{"\xE0\xA4\xB2\xE0\xA4\x82\xE0\xA4\xA1", S::Profanity, M::Word},                                                // lund
			{"\xE0\xA4\xB9\xE0\xA4\xB0\xE0\xA4\xBE\xE0\xA4\xAE\xE0\xA5\x80", S::Profanity, M::Prefix},                      // harami
			{"\xE0\xA4\x95\xE0\xA4\xAE\xE0\xA5\x80\xE0\xA4\xA8\xE0\xA4\xBE", S::Profanity, M::Word},                        // kamina
			// Slurs (English)
			{"nigger", S::Slur, M::Word},
			{"niggers", S::Slur, M::Word},
			{"nigga", S::Slur, M::Word},
			{"niggas", S::Slur, M::Word},
			{"faggot", S::Slur, M::Prefix},
			{"fag", S::Slur, M::Word},
			{"retard", S::Slur, M::Prefix},
			{"tranny", S::Slur, M::Word},
			// Slurs (caste, community, region, colour, misogyny) in Latin script
			{"randi", S::Slur, M::Word},
			{"randiya", S::Slur, M::Word},
			{"chinal", S::Slur, M::Word},
			{"chamar", S::Slur, M::Word},
			{"bhangi", S::Slur, M::Word},
			{"katua", S::Slur, M::Word},
			{"katwa", S::Slur, M::Word},
			{"chinki", S::Slur, M::Prefix},
			{"madrasi", S::Slur, M::Word},
			{"kalua", S::Slur, M::Word},
			// Slurs in Devanagari
			{"\xE0\xA4\xB0\xE0\xA4\x82\xE0\xA4\xA1\xE0\xA5\x80", S::Slur, M::Word},                                         // randi
			{"\xE0\xA4\x9A\xE0\xA4\xAE\xE0\xA4\xBE\xE0\xA4\xB0", S::Slur, M::Word},                                         // chamar
			{"\xE0\xA4\xAD\xE0\xA4\x82\xE0\xA4\x97\xE0\xA5\x80", S::Slur, M::Word},                                         // bhangi
			{"\xE0\xA4\x95\xE0\xA4\x9F\xE0\xA5\x81\xE0\xA4\x86", S::Slur, M::Word},                                         // katua
		};
		for (const FDefault& D : Defaults)
		{
			AddTerm(D.Term, D.Severity, D.Match);
		}
	}

	int FChatFilter::MatchWord(const std::u32string& Key) const
	{
		int Worst = -1;
		for (const FTerm& Term : Terms)
		{
			bool bHit = false;
			switch (Term.Match)
			{
			case EChatTermMatch::Word:
				bHit = Key == Term.Key;
				break;
			case EChatTermMatch::Prefix:
				bHit = Key.size() >= Term.Key.size() && Key.compare(0, Term.Key.size(), Term.Key) == 0;
				break;
			case EChatTermMatch::Contains:
				bHit = Key.find(Term.Key) != std::u32string::npos;
				break;
			}
			if (bHit)
			{
				Worst = std::max(Worst, static_cast<int>(Term.Severity));
			}
		}
		return Worst;
	}

	FChatFilterResult FChatFilter::Check(std::string_view Utf8, bool bMaskProfanity) const
	{
		FChatFilterResult Result;
		std::u32string Text = DecodeUtf8(Utf8);
		const std::vector<FWord> Words = SplitWords(Text);

		std::vector<int> WordSeverity(Words.size(), -1);
		std::vector<std::u32string> Keys(Words.size());
		for (std::size_t I = 0; I < Words.size(); ++I)
		{
			Keys[I] = NormaliseChatWord(std::u32string_view(Text).substr(Words[I].Begin, Words[I].End - Words[I].Begin));
			WordSeverity[I] = Keys[I].empty() ? -1 : MatchWord(Keys[I]);
		}

		// Spaced-out letters ("f u c k", "c h u t i y a"): three or more single-character words are joined and checked.
		std::size_t RunStart = 0;
		while (RunStart < Words.size())
		{
			std::size_t RunEnd = RunStart;
			while (RunEnd < Words.size() && Words[RunEnd].End - Words[RunEnd].Begin == 1 && Keys[RunEnd].size() == 1)
			{
				++RunEnd;
			}
			if (RunEnd - RunStart >= 3)
			{
				std::u32string Joined;
				for (std::size_t K = RunStart; K < RunEnd; ++K)
				{
					Joined += Text[Words[K].Begin];
				}
				const int Severity = MatchWord(NormaliseChatWord(Joined));
				if (Severity >= 0)
				{
					for (std::size_t K = RunStart; K < RunEnd; ++K)
					{
						WordSeverity[K] = std::max(WordSeverity[K], Severity);
					}
				}
			}
			RunStart = RunEnd > RunStart ? RunEnd : RunStart + 1;
		}

		bool bCountedRun = false;
		for (std::size_t I = 0; I < Words.size(); ++I)
		{
			const int Severity = WordSeverity[I];
			if (Severity < 0)
			{
				bCountedRun = false;
				continue;
			}
			const bool bSingle = Words[I].End - Words[I].Begin == 1;
			if (!(bSingle && bCountedRun))
			{
				if (Severity == static_cast<int>(EChatTermSeverity::Slur))
				{
					++Result.SlurHits;
				}
				else
				{
					++Result.ProfanityHits;
				}
			}
			bCountedRun = bSingle;

			const bool bMask = Severity == static_cast<int>(EChatTermSeverity::Slur) || bMaskProfanity;
			if (bMask)
			{
				for (std::size_t K = Words[I].Begin; K < Words[I].End; ++K)
				{
					if (!IsWhitespace(Text[K]))
					{
						Text[K] = U'*';
					}
				}
			}
		}

		Result.bBlocked = Result.SlurHits > 0;
		Result.Text = EncodeUtf8(Text);
		return Result;
	}
}
