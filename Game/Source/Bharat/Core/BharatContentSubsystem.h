// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "BharatContentSubsystem.generated.h"

/**
 * One content table: id, the generated JSON file it is built from, and the row struct that reads it.
 * Systems register their tables with BHARAT_REGISTER_CONTENT_TABLE in their own .cpp (docs/dev/CONTRACTS.md, section 2).
 */
struct BHARAT_API FBharatContentTableRegistration
{
	const TCHAR* TableId = nullptr;
	const TCHAR* FileName = nullptr;
	UScriptStruct* (*GetRowStruct)() = nullptr;
};

/** Static list filled before the subsystem starts. Function-local static avoids static-init order problems. */
BHARAT_API TArray<FBharatContentTableRegistration>& GetBharatContentTableRegistrations();

#define BHARAT_CONTENT_CONCAT_INNER(A, B) A##B
#define BHARAT_CONTENT_CONCAT(A, B) BHARAT_CONTENT_CONCAT_INNER(A, B)

/** Registers a content table. TableId and FileName are string literals; RowStruct is a USTRUCT deriving FTableRowBase. */
#define BHARAT_REGISTER_CONTENT_TABLE(TableIdLiteral, RowStruct, FileNameLiteral) \
	static const bool BHARAT_CONTENT_CONCAT(GBharatContentTableRegistered_, __LINE__) = []() \
	{ \
		GetBharatContentTableRegistrations().Add({TEXT(TableIdLiteral), TEXT(FileNameLiteral), &RowStruct::StaticStruct}); \
		return true; \
	}()

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBharatContentReloaded, FName, TableId);

/**
 * Owns every gameplay content table (prices, fines, jobs, vehicles, ...). Tables are built at start-up from
 * Content/Data/Generated/*.json, which Tools/DataBuild produces from data/tables. When a designer has baked a
 * DataTable asset at /Game/Data/DT_<TableId>, that asset is used instead. Remote-config overrides are applied on top,
 * so most balance changes need no new build (CLAUDE.md: "Content is data").
 */
UCLASS()
class BHARAT_API UBharatContentSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Returns the table or nullptr if it was never registered or failed to load. */
	UFUNCTION(BlueprintPure, Category = "Bharat|Content")
	UDataTable* GetTable(FName TableId) const;

	/** Typed row lookup. Logs once per missing row so content mistakes show up in tests. */
	template <typename TRow>
	const TRow* FindRow(FName TableId, FName RowName) const
	{
		const UDataTable* Table = GetTable(TableId);
		return Table ? Table->FindRow<TRow>(RowName, TEXT("UBharatContentSubsystem::FindRow"), /*bWarnIfRowMissing*/ true) : nullptr;
	}

	/** All rows of a table, in file order. */
	template <typename TRow>
	TArray<const TRow*> GetAllRows(FName TableId) const
	{
		TArray<const TRow*> Rows;
		if (const UDataTable* Table = GetTable(TableId))
		{
			Table->ForeachRow<TRow>(TEXT("UBharatContentSubsystem::GetAllRows"), [&Rows](const FName&, const TRow& Row) { Rows.Add(&Row); });
		}
		return Rows;
	}

	/**
	 * Applies a remote-config override, for example ("Fines", "no_helmet", "Fine", "1000").
	 * Returns false if the table, row or field does not exist or the value does not parse.
	 */
	UFUNCTION(BlueprintCallable, Category = "Bharat|Content")
	bool ApplyOverride(FName TableId, FName RowName, FName FieldName, const FString& Value);

	/** Applies a JSON object of overrides: {"Table": {"Row": {"Field": value}}}. Returns the number applied. */
	int32 ApplyOverridesJson(const FString& JsonText);

	/** Rebuilds one table from its JSON file (for the debug command and hot reload in the editor). */
	bool ReloadTable(FName TableId);

	/** Builds a table from JSON text with the registered row struct; used by tests and the loader. */
	static UDataTable* BuildTableFromJson(UObject* Outer, UScriptStruct* RowStruct, const FString& JsonText, FName TableName, TArray<FString>& OutProblems);

	/** Folder of generated JSON content. */
	static FString GetGeneratedContentDir();

	UPROPERTY(BlueprintAssignable, Category = "Bharat|Content")
	FBharatContentReloaded OnContentReloaded;

private:
	bool LoadTable(const FBharatContentTableRegistration& Registration);

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UDataTable>> Tables;

	TMap<FName, FBharatContentTableRegistration> RegistrationsById;
};
