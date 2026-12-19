// Copyright DABDABA. All rights reserved.

#include "Core/DabdabaContentSubsystem.h"

#include "Core/DabdabaLog.h"
#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UnrealType.h"

TArray<FDabdabaContentTableRegistration>& GetDabdabaContentTableRegistrations()
{
	static TArray<FDabdabaContentTableRegistration> Registrations;
	return Registrations;
}

FString UDabdabaContentSubsystem::GetGeneratedContentDir()
{
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Data"), TEXT("Generated"));
}

void UDabdabaContentSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	int32 Loaded = 0;
	for (const FDabdabaContentTableRegistration& Registration : GetDabdabaContentTableRegistrations())
	{
		RegistrationsById.Add(FName(Registration.TableId), Registration);
		Loaded += LoadTable(Registration) ? 1 : 0;
	}
	UE_LOG(LogDabdabaCore, Log, TEXT("Content: %d of %d tables loaded from %s"), Loaded, RegistrationsById.Num(), *GetGeneratedContentDir());
}

void UDabdabaContentSubsystem::Deinitialize()
{
	Tables.Reset();
	RegistrationsById.Reset();
	Super::Deinitialize();
}

UDataTable* UDabdabaContentSubsystem::GetTable(FName TableId) const
{
	const TObjectPtr<UDataTable>* Found = Tables.Find(TableId);
	return Found ? Found->Get() : nullptr;
}

bool UDabdabaContentSubsystem::LoadTable(const FDabdabaContentTableRegistration& Registration)
{
	const FName TableId(Registration.TableId);
	UScriptStruct* RowStruct = Registration.GetRowStruct ? Registration.GetRowStruct() : nullptr;
	if (!RowStruct)
	{
		UE_LOG(LogDabdabaCore, Error, TEXT("Content table %s has no row struct"), Registration.TableId);
		return false;
	}

	// A baked asset wins: designers can tweak a table in the editor and ship it without touching JSON.
	const FString AssetPath = FString::Printf(TEXT("/Game/Data/DT_%s.DT_%s"), Registration.TableId, Registration.TableId);
	if (UDataTable* Baked = LoadObject<UDataTable>(nullptr, *AssetPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		if (Baked->GetRowStruct() == RowStruct)
		{
			Tables.Add(TableId, Baked);
			return true;
		}
		UE_LOG(LogDabdabaCore, Warning, TEXT("Baked table %s uses a different row struct; falling back to JSON"), *AssetPath);
	}

	const FString FilePath = FPaths::Combine(GetGeneratedContentDir(), Registration.FileName);
	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *FilePath))
	{
		UE_LOG(LogDabdabaCore, Error, TEXT("Content file missing: %s (run Scripts/build_data)"), *FilePath);
		return false;
	}

	TArray<FString> Problems;
	UDataTable* Table = BuildTableFromJson(this, RowStruct, JsonText, FName(*FString::Printf(TEXT("DT_%s"), Registration.TableId)), Problems);
	for (const FString& Problem : Problems)
	{
		UE_LOG(LogDabdabaCore, Warning, TEXT("Content %s: %s"), Registration.TableId, *Problem);
	}
	if (!Table)
	{
		return false;
	}
	Tables.Add(TableId, Table);
	return true;
}

UDataTable* UDabdabaContentSubsystem::BuildTableFromJson(UObject* Outer, UScriptStruct* RowStruct, const FString& JsonText, FName TableName, TArray<FString>& OutProblems)
{
	UDataTable* Table = NewObject<UDataTable>(Outer, TableName, RF_Transient);
	Table->RowStruct = RowStruct;
	OutProblems = Table->CreateTableFromJSONString(JsonText);
	if (Table->GetRowMap().Num() == 0)
	{
		OutProblems.Add(TEXT("table has no rows"));
		return nullptr;
	}
	return Table;
}

bool UDabdabaContentSubsystem::ReloadTable(FName TableId)
{
	const FDabdabaContentTableRegistration* Registration = RegistrationsById.Find(TableId);
	if (!Registration)
	{
		return false;
	}
	Tables.Remove(TableId);
	const bool bLoaded = LoadTable(*Registration);
	if (bLoaded)
	{
		OnContentReloaded.Broadcast(TableId);
	}
	return bLoaded;
}

bool UDabdabaContentSubsystem::ApplyOverride(FName TableId, FName RowName, FName FieldName, const FString& Value)
{
	UDataTable* Table = GetTable(TableId);
	if (!Table)
	{
		return false;
	}
	uint8* Row = Table->FindRowUnchecked(RowName);
	if (!Row)
	{
		return false;
	}
	const FProperty* Property = Table->GetRowStruct()->FindPropertyByName(FieldName);
	if (!Property)
	{
		return false;
	}
	void* ValuePtr = Property->ContainerPtrToValuePtr<void>(Row);
	// ImportText_Direct returns nullptr when the text does not parse for this property type.
	if (Property->ImportText_Direct(*Value, ValuePtr, nullptr, PPF_None) == nullptr)
	{
		UE_LOG(LogDabdabaCore, Warning, TEXT("Override %s.%s.%s rejected value '%s'"), *TableId.ToString(), *RowName.ToString(), *FieldName.ToString(), *Value);
		return false;
	}
	OnContentReloaded.Broadcast(TableId);
	return true;
}

int32 UDabdabaContentSubsystem::ApplyOverridesJson(const FString& JsonText)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogDabdabaCore, Warning, TEXT("Content overrides are not valid JSON"));
		return 0;
	}

	int32 Applied = 0;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& TablePair : Root->Values)
	{
		const TSharedPtr<FJsonObject>* RowsObject = nullptr;
		if (!TablePair.Value.IsValid() || !TablePair.Value->TryGetObject(RowsObject))
		{
			continue;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& RowPair : (*RowsObject)->Values)
		{
			const TSharedPtr<FJsonObject>* FieldsObject = nullptr;
			if (!RowPair.Value.IsValid() || !RowPair.Value->TryGetObject(FieldsObject))
			{
				continue;
			}
			for (const TPair<FString, TSharedPtr<FJsonValue>>& FieldPair : (*FieldsObject)->Values)
			{
				FString ValueText;
				if (FieldPair.Value.IsValid() && FieldPair.Value->TryGetString(ValueText))
				{
					Applied += ApplyOverride(FName(*TablePair.Key), FName(*RowPair.Key), FName(*FieldPair.Key), ValueText) ? 1 : 0;
				}
				else if (FieldPair.Value.IsValid() && FieldPair.Value->Type == EJson::Number)
				{
					Applied += ApplyOverride(FName(*TablePair.Key), FName(*RowPair.Key), FName(*FieldPair.Key), FString::SanitizeFloat(FieldPair.Value->AsNumber(), 0)) ? 1 : 0;
				}
				else if (FieldPair.Value.IsValid() && FieldPair.Value->Type == EJson::Boolean)
				{
					Applied += ApplyOverride(FName(*TablePair.Key), FName(*RowPair.Key), FName(*FieldPair.Key), FieldPair.Value->AsBool() ? TEXT("true") : TEXT("false")) ? 1 : 0;
				}
			}
		}
	}
	return Applied;
}

#if DABDABA_WITH_DEBUG_COMMANDS
static FAutoConsoleCommandWithWorldAndArgs GDabdabaContentReloadCommand(
	TEXT("Dabdaba.Content.Reload"),
	TEXT("Dabdaba.Content.Reload <TableId>: rebuilds a content table from Content/Data/Generated."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
		if (!Content || Args.Num() < 1)
		{
			UE_LOG(LogDabdabaCore, Display, TEXT("Usage: Dabdaba.Content.Reload <TableId>"));
			return;
		}
		UE_LOG(LogDabdabaCore, Display, TEXT("Reload %s: %s"), *Args[0], Content->ReloadTable(FName(*Args[0])) ? TEXT("ok") : TEXT("failed"));
	}));

static FAutoConsoleCommandWithWorldAndArgs GDabdabaContentListCommand(
	TEXT("Dabdaba.Content.List"),
	TEXT("Lists every content table and its row count."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
		UDabdabaContentSubsystem* Content = GameInstance ? GameInstance->GetSubsystem<UDabdabaContentSubsystem>() : nullptr;
		if (!Content)
		{
			return;
		}
		for (const FDabdabaContentTableRegistration& Registration : GetDabdabaContentTableRegistrations())
		{
			const UDataTable* Table = Content->GetTable(FName(Registration.TableId));
			UE_LOG(LogDabdabaCore, Display, TEXT("%-20s %4d rows  (%s)"), Registration.TableId, Table ? Table->GetRowMap().Num() : -1, Registration.FileName);
		}
	}));
#endif
