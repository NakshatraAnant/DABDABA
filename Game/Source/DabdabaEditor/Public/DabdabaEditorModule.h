// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Logging/LogMacros.h"
#include "Modules/ModuleInterface.h"

DABDABAEDITOR_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaEditor, Log, All);

/**
 * Editor-only module: map import (Tools/MapPipeline output), content DataTable baking and map creation.
 * The heavy lifting runs in the editor Python scripts under Content/Python; this module adds the Tools > Dabdaba menu,
 * Dabdaba.Editor.* console commands, the DabdabaImportMap commandlet and the C++ helpers those scripts call
 * (UDabdabaEditorLibrary) for the few things Python cannot do (landscape import, mesh building, instanced actors).
 */
class DABDABAEDITOR_API FDabdabaEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/** Names of the editor scripts in Content/Python, in the order a full import runs them. */
	static const TArray<FString>& GetImportSteps();

	/** Runs one Content/Python script with arguments; returns false and logs the Python errors on failure. */
	static bool RunEditorScript(const FString& ScriptName, const FString& Args);

private:
	void RegisterMenus();

	TArray<class IConsoleObject*> ConsoleObjects;
};
