// UI text: every string a player reads comes from the BharatUI string table (docs/manual/WS-G.md, "Translations").

#pragma once

#include "CoreMinimal.h"

BHARAT_API DECLARE_LOG_CATEGORY_EXTERN(LogBharatUI, Log, All);

/**
 * Looks up text in Content/Localization/StringTables/<language>/BharatUI.csv. Languages: en, hi (Devanagari) and
 * hi-Latn (Hinglish). A key missing from the chosen language falls back to English, then to the key itself, so a
 * player never sees an engine error string.
 */
namespace BharatText
{
	/** Language codes with a table, in the order the settings screen lists them. */
	BHARAT_API const TArray<FString>& Languages();

	/** Loads the tables for Language. Unknown codes fall back to English. Safe to call again at any time. */
	BHARAT_API void SetLanguage(const FString& Language);
	BHARAT_API const FString& GetLanguage();

	BHARAT_API FText Get(const TCHAR* Key);
	BHARAT_API FText Get(const FString& Key);
	BHARAT_API FText Get(FName Key);
	BHARAT_API bool Has(const FString& Key);

	/** Text with {0}, {1}... filled in. */
	template <typename... TArgs>
	FText Format(const TCHAR* Key, TArgs&&... Args)
	{
		return FText::Format(FTextFormat(Get(Key)), Forward<TArgs>(Args)...);
	}

	/** A friendly sentence for a backend reason code such as "cooldown" (Server/nakama/src/errors.ts). */
	BHARAT_API FText Reason(const FString& ReasonCode);

	/** Digits grouped the Indian way: 1234567 is "12,34,567". */
	BHARAT_API FString GroupDigits(int64 Value);
	BHARAT_API FText Rupees(int64 Value);
	BHARAT_API FText Gold(int64 Value);

	/** "Map data (c) OpenStreetMap contributors, ODbL". Shown on every map view and in the credits. */
	BHARAT_API FText MapCredit();

	/** Reads a Key,SourceString CSV into Out. Returns false when the text has no valid header. */
	BHARAT_API bool ParseCsv(const FString& Csv, TMap<FString, FString>& Out);
}
