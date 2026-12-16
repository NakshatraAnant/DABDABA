// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "BharatImportMapCommandlet.generated.h"

/**
 * Headless map import:
 *   UnrealEditor-Cmd.exe Bharat.uproject -run=BharatImportMap -Region=mumbai_slice [-Steps=maps,map,history,data] -unattended -nopause
 * Runs the Content/Python import scripts in order (create maps, import the pipeline export, place history sites, bake
 * DataTables) and returns 0 only if every step succeeded, so CI can gate on it.
 */
UCLASS()
class UBharatImportMapCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UBharatImportMapCommandlet();

	virtual int32 Main(const FString& Params) override;

	/** Maps a -Steps token to its script; exposed for tests. Returns an empty string for an unknown token. */
	static FString ScriptForStep(const FString& Step);
};
