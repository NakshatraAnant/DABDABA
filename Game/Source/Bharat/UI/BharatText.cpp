// See BharatText.h.

#include "UI/BharatText.h"

#include "Internationalization/StringTableRegistry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Csv/CsvParser.h"

DEFINE_LOG_CATEGORY(LogBharatUI);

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

	bool LoadUiTable(const FString& Language, TMap<FString, FString>& Out)
	{
		const FString File = FPaths::ProjectContentDir() / TEXT("Localization/StringTables") / Language / TEXT("BharatUI.csv");
		FString Csv;
		if (!FFileHelper::LoadFileToString(Csv, *File) || !BharatText::ParseCsv(Csv, Out))
		{
			UE_LOG(LogBharatUI, Error, TEXT("Cannot read the string table %s"), *File);
			return false;
		}
		return true;
	}

	const FString* FindUiString(const FString& Key)
	{
		FTextState& S = UiTextState();
		if (S.Language.IsEmpty())
		{
			BharatText::SetLanguage(EnglishCode);
		}
		if (const FString* Found = S.Strings.Find(Key))
		{
			return Found;
		}
		return S.EnglishStrings.Find(Key);
	}
}

const TArray<FString>& BharatText::Languages()
{
	static const TArray<FString> Codes = { TEXT("en"), TEXT("hi"), TEXT("hi-Latn") };
	return Codes;
}

void BharatText::SetLanguage(const FString& Language)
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

const FString& BharatText::GetLanguage()
{
	if (UiTextState().Language.IsEmpty())
	{
		SetLanguage(EnglishCode);
	}
	return UiTextState().Language;
}

FText BharatText::Get(const FString& Key)
{
	const FString* Found = FindUiString(Key);
	if (!Found)
	{
		UE_LOG(LogBharatUI, Warning, TEXT("No string for key %s"), *Key);
	}
	return FText::FromString(Found ? *Found : Key);
}

FText BharatText::Get(const TCHAR* Key)
{
	return Get(FString(Key));
}

FText BharatText::Get(FName Key)
{
	return Get(Key.ToString());
}

bool BharatText::Has(const FString& Key)
{
	return FindUiString(Key) != nullptr;
}

FText BharatText::Reason(const FString& ReasonCode)
{
	const FString Key = TEXT("Reason.") + ReasonCode;
	return Has(Key) ? Get(Key) : Get(TEXT("Reason.internal"));
}

FString BharatText::GroupDigits(int64 Value)
{
	FString Digits = FString::Printf(TEXT("%llu"), Value < 0 ? static_cast<uint64>(-(Value + 1)) + 1u : static_cast<uint64>(Value));
	// The last three digits form one group and the rest go in pairs.
	for (int32 At = Digits.Len() - 3; At > 0; At -= 2)
	{
		Digits.InsertAt(At, TEXT(','));
	}
	return Value < 0 ? TEXT("-") + Digits : Digits;
}

FText BharatText::Rupees(int64 Value)
{
	return FText::FromString((Value < 0 ? FString(TEXT("-\u20B9")) : FString(TEXT("\u20B9"))) + GroupDigits(Value).Replace(TEXT("-"), TEXT("")));
}

FText BharatText::Gold(int64 Value)
{
	return Format(TEXT("Common.GoldAmount"), FText::FromString(GroupDigits(Value)));
}

FText BharatText::MapCredit()
{
	// WS-B generates this table with the map data. Until it is imported, the same credit comes from the UI table.
	static const FName TableId(TEXT("/Game/UI/Strings/ST_MapAttribution.ST_MapAttribution"));
	if (FStringTableRegistry::Get().FindStringTable(TableId).IsValid())
	{
		return FText::FromStringTable(TableId, TEXT("Map.Attribution.Short"));
	}
	return Get(TEXT("Map.Attribution"));
}

bool BharatText::ParseCsv(const FString& Csv, TMap<FString, FString>& Out)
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
