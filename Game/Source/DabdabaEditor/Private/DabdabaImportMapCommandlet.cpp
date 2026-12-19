// Copyright DABDABA. All rights reserved.

#include "DabdabaImportMapCommandlet.h"

#include "DabdabaEditorModule.h"
#include "Misc/Parse.h"

UDabdabaImportMapCommandlet::UDabdabaImportMapCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
	ShowErrorCount = true;
}

FString UDabdabaImportMapCommandlet::ScriptForStep(const FString& Step)
{
	if (Step == TEXT("maps"))
	{
		return TEXT("dabdaba_create_maps.py");
	}
	if (Step == TEXT("map"))
	{
		return TEXT("dabdaba_map_import.py");
	}
	if (Step == TEXT("history"))
	{
		return TEXT("dabdaba_history_place.py");
	}
	if (Step == TEXT("data"))
	{
		return TEXT("dabdaba_import_data.py");
	}
	return FString();
}

int32 UDabdabaImportMapCommandlet::Main(const FString& Params)
{
	FString Region = TEXT("mumbai_slice");
	FParse::Value(*Params, TEXT("Region="), Region);
	FString StepsParam = TEXT("maps,map,history,data");
	FParse::Value(*Params, TEXT("Steps="), StepsParam, /*bShouldStopOnSeparator*/ false);

	TArray<FString> Steps;
	StepsParam.ParseIntoArray(Steps, TEXT(","), /*InCullEmpty*/ true);
	TArray<FString> Scripts;
	for (FString& Step : Steps)
	{
		Step.TrimStartAndEndInline();
		const FString Script = ScriptForStep(Step.ToLower());
		if (Script.IsEmpty())
		{
			UE_LOG(LogDabdabaEditor, Error, TEXT("Unknown step '%s' (use maps, map, history, data)"), *Step);
			return 2;
		}
		Scripts.Add(Script);
	}

	for (const FString& Script : Scripts)
	{
		UE_LOG(LogDabdabaEditor, Display, TEXT("DabdabaImportMap: %s for region %s"), *Script, *Region);
		if (!FDabdabaEditorModule::RunEditorScript(Script, FString::Printf(TEXT("--region %s --headless"), *Region)))
		{
			return 1;
		}
	}
	UE_LOG(LogDabdabaEditor, Display, TEXT("DabdabaImportMap: %d step(s) finished for %s"), Scripts.Num(), *Region);
	return 0;
}
