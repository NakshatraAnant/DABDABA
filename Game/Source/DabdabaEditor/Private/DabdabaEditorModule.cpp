// Copyright DABDABA. All rights reserved.

#include "DabdabaEditorModule.h"

#include "HAL/IConsoleManager.h"
#include "IPythonScriptPlugin.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PythonScriptTypes.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "DabdabaEditor"

DEFINE_LOG_CATEGORY(LogDabdabaEditor);

namespace DabdabaEditor
{
	/** The default region imported by the menu entries and console commands (DECISIONS.md D-028). */
	static const TCHAR* DefaultRegion = TEXT("mumbai_slice");
}

const TArray<FString>& FDabdabaEditorModule::GetImportSteps()
{
	static const TArray<FString> Steps = {
		TEXT("dabdaba_create_maps.py"),
		TEXT("dabdaba_map_import.py"),
		TEXT("dabdaba_history_place.py"),
		TEXT("dabdaba_import_data.py"),
	};
	return Steps;
}

bool FDabdabaEditorModule::RunEditorScript(const FString& ScriptName, const FString& Args)
{
	IPythonScriptPlugin* Python = IPythonScriptPlugin::Get();
	if (!Python || !Python->IsPythonAvailable())
	{
		UE_LOG(LogDabdabaEditor, Error, TEXT("Python is not available: enable the Python Editor Script Plugin (Dabdaba.uproject lists it)."));
		return false;
	}
	const FString ScriptPath = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Python"), ScriptName));
	if (!FPaths::FileExists(ScriptPath))
	{
		UE_LOG(LogDabdabaEditor, Error, TEXT("Editor script not found: %s"), *ScriptPath);
		return false;
	}

	FPythonCommandEx Command;
	Command.ExecutionMode = EPythonCommandExecutionMode::ExecuteFile;
	Command.FileExecutionScope = EPythonFileExecutionScope::Public;
	// ExecuteFile treats the first token as the file and the rest as sys.argv[1:].
	Command.Command = FString::Printf(TEXT("\"%s\" %s"), *ScriptPath, *Args);
	const bool bOk = Python->ExecPythonCommandEx(Command);
	bool bScriptReportedError = false;
	for (const FPythonLogOutputEntry& Entry : Command.LogOutput)
	{
		if (Entry.Type == EPythonLogOutputType::Error)
		{
			bScriptReportedError = true;
			UE_LOG(LogDabdabaEditor, Error, TEXT("[%s] %s"), *ScriptName, *Entry.Output);
		}
		else
		{
			UE_LOG(LogDabdabaEditor, Log, TEXT("[%s] %s"), *ScriptName, *Entry.Output);
		}
	}
	if (!bOk || bScriptReportedError)
	{
		UE_LOG(LogDabdabaEditor, Error, TEXT("%s failed: %s"), *ScriptName, *Command.CommandResult);
		return false;
	}
	UE_LOG(LogDabdabaEditor, Display, TEXT("%s finished"), *ScriptName);
	return true;
}

void FDabdabaEditorModule::StartupModule()
{
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FDabdabaEditorModule::RegisterMenus));

#if DABDABA_WITH_DEBUG_COMMANDS
	auto RegisterScriptCommand = [this](const TCHAR* Name, const TCHAR* Help, const TCHAR* Script)
	{
		const FString ScriptName = Script;
		ConsoleObjects.Add(IConsoleManager::Get().RegisterConsoleCommand(Name, Help,
			FConsoleCommandWithArgsDelegate::CreateLambda([ScriptName](const TArray<FString>& Args)
			{
				const FString Region = Args.Num() > 0 ? Args[0] : FString(DabdabaEditor::DefaultRegion);
				RunEditorScript(ScriptName, FString::Printf(TEXT("--region %s"), *Region));
			}),
			ECVF_Default));
	};
	RegisterScriptCommand(TEXT("Dabdaba.Editor.CreateMaps"), TEXT("Creates the Mumbai, Frontend, Transition and LagTest maps. Arg: region id."), TEXT("dabdaba_create_maps.py"));
	RegisterScriptCommand(TEXT("Dabdaba.Editor.ImportMap"), TEXT("Imports the map pipeline export into the region's World Partition map. Arg: region id."), TEXT("dabdaba_map_import.py"));
	RegisterScriptCommand(TEXT("Dabdaba.Editor.PlaceHistory"), TEXT("Places heritage plaques and mission triggers. Arg: region id."), TEXT("dabdaba_history_place.py"));
	RegisterScriptCommand(TEXT("Dabdaba.Editor.BakeData"), TEXT("Bakes Content/Data/Generated/*.json into /Game/Data DataTables."), TEXT("dabdaba_import_data.py"));
	ConsoleObjects.Add(IConsoleManager::Get().RegisterConsoleCommand(TEXT("Dabdaba.Editor.ImportAll"),
		TEXT("Runs every import step for a region (default mumbai_slice)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Region = Args.Num() > 0 ? Args[0] : FString(DabdabaEditor::DefaultRegion);
			for (const FString& Step : GetImportSteps())
			{
				if (!RunEditorScript(Step, FString::Printf(TEXT("--region %s"), *Region)))
				{
					break;
				}
			}
		}),
		ECVF_Default));
#endif
}

void FDabdabaEditorModule::ShutdownModule()
{
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
	for (IConsoleObject* Object : ConsoleObjects)
	{
		IConsoleManager::Get().UnregisterConsoleObject(Object);
	}
	ConsoleObjects.Reset();
}

void FDabdabaEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);
	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
	FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("Dabdaba"), LOCTEXT("DabdabaSection", "Dabdaba"));

	auto AddScriptEntry = [&Section](const FName Name, const FText& Label, const FText& Tooltip, const FString& Script)
	{
		Section.AddMenuEntry(Name, Label, Tooltip, FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([Script]()
		{
			RunEditorScript(Script, FString::Printf(TEXT("--region %s"), DabdabaEditor::DefaultRegion));
		})));
	};
	AddScriptEntry(TEXT("DabdabaCreateMaps"), LOCTEXT("CreateMaps", "Create Dabdaba Maps"),
		LOCTEXT("CreateMapsTip", "Creates Mumbai_WP (World Partition, zone data layers), Frontend, Transition and LagTest."), TEXT("dabdaba_create_maps.py"));
	AddScriptEntry(TEXT("DabdabaImportMap"), LOCTEXT("ImportMap", "Import Mumbai Slice"),
		LOCTEXT("ImportMapTip", "Imports Tools/MapPipeline/build/mumbai_slice/export into Mumbai_WP."), TEXT("dabdaba_map_import.py"));
	AddScriptEntry(TEXT("DabdabaPlaceHistory"), LOCTEXT("PlaceHistory", "Place Heritage Sites"),
		LOCTEXT("PlaceHistoryTip", "Places plaques, memorials and mission triggers from the history importer."), TEXT("dabdaba_history_place.py"));
	AddScriptEntry(TEXT("DabdabaBakeData"), LOCTEXT("BakeData", "Bake Content DataTables"),
		LOCTEXT("BakeDataTip", "Bakes Content/Data/Generated/*.json into /Game/Data/DT_<Table> assets."), TEXT("dabdaba_import_data.py"));
	AddScriptEntry(TEXT("DabdabaBuildLook"), LOCTEXT("BuildLook", "Build Look Assets"),
		LOCTEXT("BuildLookTip", "Builds the master materials, their surfaces, the parameter collections and the open map's lights from data/tables/look.json."), TEXT("dabdaba_look_setup.py"));
	AddScriptEntry(TEXT("DabdabaExportLook"), LOCTEXT("ExportLook", "Export Look Data"),
		LOCTEXT("ExportLookTip", "Writes the colour, roughness, metal and texel density of every surface for the look check in CI."), TEXT("dabdaba_look_export.py"));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FDabdabaEditorModule, DabdabaEditor);
