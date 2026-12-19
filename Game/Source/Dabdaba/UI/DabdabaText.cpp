// See DabdabaText.h.

#include "UI/DabdabaText.h"

#include "Internationalization/StringTableRegistry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"

DEFINE_LOG_CATEGORY(LogDabdabaUI);

namespace
{
	const FString EnglishCode = TEXT("en");

	struct FTextState
	{
		FString Language;
		TMap<FString, FString> Strings;
		TMap<FString, FString> EnglishStrings;
	};

	FTextState& UiTextState()
	{
		static FTextState Instance;
		return Instance;
	}

	/** The interface texts and the story texts of one language. Their keys never clash: the data build checks it. */
	bool LoadUiTable(const FString& Language, TMap<FString, FString>& Out)
	{
		bool bAll = true;
		for (const TCHAR* Table : { TEXT("DabdabaUI.csv"), TEXT("DabdabaStory.csv") })
		{
			const FString File = FPaths::ProjectContentDir() / TEXT("Localization/StringTables") / Language / Table;
			FString Csv;
			if (!FFileHelper::LoadFileToString(Csv, *File) || !DabdabaText::ParseCsv(Csv, Out))
			{
				UE_LOG(LogDabdabaUI, Error, TEXT("Cannot read the string table %s"), *File);
				bAll = false;
			}
		}
		return bAll;
	}

	const FString* FindUiString(const FString& Key)
	{
		FTextState& S = UiTextState();
		if (S.Language.IsEmpty())
		{
			DabdabaText::SetLanguage(EnglishCode);
		}
		if (const FString* Found = S.Strings.Find(Key))
		{
			return Found;
		}
		return S.EnglishStrings.Find(Key);
	}
}

const TArray<FString>& DabdabaText::Languages()
{
	static const TArray<FString> Codes = { TEXT("en"), TEXT("hi"), TEXT("hi-Latn") };
	return Codes;
}

void DabdabaText::SetLanguage(const FString& Language)
{
	FTextState& S = UiTextState();
	const FString Wanted = Languages().Contains(Language) ? Language : EnglishCode;
	if (S.Language == Wanted)
	{
		return;
	}
	S.Language = Wanted;
	if (S.EnglishStrings.Num() == 0)
	{
		LoadUiTable(EnglishCode, S.EnglishStrings);
	}
	S.Strings.Reset();
	if (Wanted != EnglishCode)
	{
		LoadUiTable(Wanted, S.Strings);
	}
}

const FString& DabdabaText::GetLanguage()
{
	if (UiTextState().Language.IsEmpty())
	{
		SetLanguage(EnglishCode);
	}
	return UiTextState().Language;
}

FText DabdabaText::Get(const FString& Key)
{
	const FString* Found = FindUiString(Key);
	if (!Found)
	{
		UE_LOG(LogDabdabaUI, Warning, TEXT("No string for key %s"), *Key);
	}
	return FText::FromString(Found ? *Found : Key);
}

FText DabdabaText::Get(const TCHAR* Key)
{
	return Get(FString(Key));
}

FText DabdabaText::Get(FName Key)
{
	return Get(Key.ToString());
}

FText DabdabaText::RowName(FName RowId, const FText& TableName)
{
	const FString Key = TEXT("Name.") + RowId.ToString();
	return Has(Key) ? Get(Key) : TableName;
}

bool DabdabaText::Has(const FString& Key)
{
	return FindUiString(Key) != nullptr;
}

FText DabdabaText::Reason(const FString& ReasonCode)
{
	const FString Key = TEXT("Reason.") + ReasonCode;
	return Has(Key) ? Get(Key) : Get(TEXT("Reason.internal"));
}

FString DabdabaText::GroupDigits(int64 Value)
{
	FString Digits = FString::Printf(TEXT("%llu"), Value < 0 ? static_cast<uint64>(-(Value + 1)) + 1u : static_cast<uint64>(Value));
	// The last three digits form one group and the rest go in pairs.
	for (int32 At = Digits.Len() - 3; At > 0; At -= 2)
	{
		Digits.InsertAt(At, TEXT(','));
	}
	return Value < 0 ? TEXT("-") + Digits : Digits;
}

FText DabdabaText::Rupees(int64 Value)
{
	return FText::FromString((Value < 0 ? FString(TEXT("-\u20B9")) : FString(TEXT("\u20B9"))) + GroupDigits(Value).Replace(TEXT("-"), TEXT("")));
}

FText DabdabaText::Gold(int64 Value)
{
	return Format(TEXT("Common.GoldAmount"), FText::FromString(GroupDigits(Value)));
}

FText DabdabaText::MapCredit()
{
	// WS-B generates this table with the map data. Until it is imported, the same credit comes from the UI table.
	static const FName TableId(TEXT("/Game/UI/Strings/ST_MapAttribution.ST_MapAttribution"));
	if (FStringTableRegistry::Get().FindStringTable(TableId).IsValid())
	{
		return FText::FromStringTable(TableId, TEXT("Map.Attribution.Short"));
	}
	return Get(TEXT("Map.Attribution"));
}

bool DabdabaText::ParseCsv(const FString& Csv, TMap<FString, FString>& Out)
{
	const FCsvParser Parser(Csv);
	const FCsvParser::FRows& Rows = Parser.GetRows();
	if (Rows.Num() == 0 || Rows[0].Num() < 2 || FString(Rows[0][0]) != TEXT("Key") || FString(Rows[0][1]) != TEXT("SourceString"))
	{
		return false;
	}
	for (int32 Index = 1; Index < Rows.Num(); ++Index)
	{
		if (Rows[Index].Num() >= 2 && FCString::Strlen(Rows[Index][0]) > 0)
		{
			Out.Add(Rows[Index][0], FString(Rows[Index][1]).ReplaceEscapedCharWithChar());
		}
	}
	return true;
}
