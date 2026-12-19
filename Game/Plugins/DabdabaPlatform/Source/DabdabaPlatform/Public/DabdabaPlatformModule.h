// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

class IDabdabaPlatformBridge;

DABDABAPLATFORM_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaPlatformBridge, Log, All);

class DABDABAPLATFORM_API FDabdabaPlatformModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/** The bridge for this platform. Valid between module start-up and shut-down. */
	static IDabdabaPlatformBridge& GetBridge();

	static bool IsAvailable();

private:
	TUniquePtr<IDabdabaPlatformBridge> Bridge;
};
