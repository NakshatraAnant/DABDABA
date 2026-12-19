// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "DabdabaLookCaptureCommandlet.generated.h"

/**
 * The photo-match pictures on every tier:
 *   UnrealEditor-Cmd.exe Dabdaba.uproject -run=DabdabaLookCapture [-Tiers=Standard,High,Ultra] [-Shots=<ids>] [-AllPresets]
 * A commandlet cannot draw a game frame, so it starts the game once per tier with -LookCapture, with the mobile renderer
 * and the tier's size, and waits for it. Returns 0 only when every picture was saved.
 */
UCLASS()
class UDabdabaLookCaptureCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDabdabaLookCaptureCommandlet();

	virtual int32 Main(const FString& Params) override;

	/** Command line of the game for one tier; empty for an unknown tier. Exposed for tests. */
	static FString GameArguments(const FString& Project, const FString& Tier, const FString& Shots, bool bAllPresets);
};
