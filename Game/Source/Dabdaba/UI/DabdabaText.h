// UI text: every string a player reads comes from the DabdabaUI string table (docs/manual/WS-G.md, "Translations").

#pragma once

#include "CoreMinimal.h"

DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaUI, Log, All);

/**
 * Looks up text in Content/Localization/StringTables/<language>/DabdabaUI.csv. Languages: en, hi (Devanagari) and
 * hi-Latn (Hinglish). A key missing from the chosen language falls back to English, then to the key itself, so a
 * player never sees an engine error string.
 */
namespace DabdabaText
{
	/** Language codes with a table, in the order the settings screen lists them. */
	DABDABA_API const TArray<FString>& Languages();

	/** Loads the tables for Language. Unknown codes fall back to English. Safe to call again at any time. */
	DABDABA_API void SetLanguage(const FString& Language);
	DABDABA_API const FString& GetLanguage();

	DABDABA_API FText Get(const TCHAR* Key);
	DABDABA_API FText Get(const FString& Key);
	DABDABA_API FText Get(FName Key);
	DABDABA_API bool Has(const FString& Key);

	/** Name of an item, shop, vehicle or heist in the player's language (key "Name.<row id>"), or the data table's own name. */
	DABDABA_API FText RowName(FName RowId, const FText& TableName);

	/** Text with {0}, {1}... filled in. */
	template <typename... TArgs>
	FText Format(const TCHAR* Key, TArgs&&... Args)
	{
		return FText::Format(FTextFormat(Get(Key)), Forward<TArgs>(Args)...);
	}

	/** A friendly sentence for a backend reason code such as "cooldown" (Server/nakama/src/errors.ts). */
	DABDABA_API FText Reason(const FString& ReasonCode);

	/** Digits grouped the Indian way: 1234567 is "12,34,567". */
	DABDABA_API FString GroupDigits(int64 Value);
	DABDABA_API FText Rupees(int64 Value);
	DABDABA_API FText Gold(int64 Value);

	/** "Map data (c) OpenStreetMap contributors, ODbL". Shown on every map view and in the credits. */
	DABDABA_API FText MapCredit();

	/** Reads a Key,SourceString CSV into Out. Returns false when the text has no valid header. */
	DABDABA_API bool ParseCsv(const FString& Csv, TMap<FString, FString>& Out);
}
