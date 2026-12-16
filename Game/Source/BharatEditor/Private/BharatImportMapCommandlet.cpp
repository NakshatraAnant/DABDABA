// Copyright [Working title]. All rights reserved.

#include "BharatImportMapCommandlet.h"

#include "BharatEditorModule.h"
#include "Misc/Parse.h"

UBharatImportMapCommandlet::UBharatImportMapCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
	ShowErrorCount = true;
}

FString UBharatImportMapCommandlet::ScriptForStep(const FString& Step)
{
	if (Step == TEXT("maps"))
	{
		return TEXT("bharat_create_maps.py");
	}
	if (Step == TEXT("map"))
	{
		return TEXT("bharat_map_import.py");
	}
	if (Step == TEXT("history"))
	{
		return TEXT("bharat_history_place.py");
	}
	if (Step == TEXT("data"))
	{
		return TEXT("bharat_import_data.py");
	}
	return FString();
}

int32 UBharatImportMapCommandlet::Main(const FString& Params)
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
			UE_LOG(LogBharatEditor, Error, TEXT("Unknown step '%s' (use maps, map, history, data)"), *Step);
			return 2;
		}
		Scripts.Add(Script);
	}

	for (const FString& Script : Scripts)
	{
		UE_LOG(LogBharatEditor, Display, TEXT("BharatImportMap: %s for region %s"), *Script, *Region);
		if (!FBharatEditorModule::RunEditorScript(Script, FString::Printf(TEXT("--region %s --headless"), *Region)))
		{
			return 1;
		}
	}
	UE_LOG(LogBharatEditor, Display, TEXT("BharatImportMap: %d step(s) finished for %s"), Scripts.Num(), *Region);
	return 0;
}
