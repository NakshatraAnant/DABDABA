// Copyright [Working title]. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleInterface.h"

class IBharatPlatformBridge;

BHARATPLATFORM_API DECLARE_LOG_CATEGORY_EXTERN(LogBharatPlatformBridge, Log, All);

class BHARATPLATFORM_API FBharatPlatformModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/** The bridge for this platform. Valid between module start-up and shut-down. */
	static IBharatPlatformBridge& GetBridge();

	static bool IsAvailable();

private:
	TUniquePtr<IBharatPlatformBridge> Bridge;
};
