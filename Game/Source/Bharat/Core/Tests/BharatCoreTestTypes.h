// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"

#include "BharatCoreTestTypes.generated.h"

/** Row used only by the Core automation tests to exercise content loading and overrides. */
USTRUCT()
struct FBharatCoreTestRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY() FString DisplayName;
	UPROPERTY() int32 Price = 0;
	UPROPERTY() float Rate = 0.f;
	UPROPERTY() bool bEnabled = false;
	UPROPERTY() TArray<FString> Tags;
};
