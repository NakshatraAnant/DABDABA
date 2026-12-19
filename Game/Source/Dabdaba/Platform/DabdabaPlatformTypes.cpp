// Copyright DABDABA. All rights reserved.

#include "Platform/DabdabaPlatformTypes.h"

#include "Core/DabdabaContentSubsystem.h"
#include "Platform/DabdabaPlatformBridgeAccess.h"

#if DABDABA_HAS_PLATFORM_BRIDGE
#include "DabdabaPlatformModule.h"
#endif

DEFINE_LOG_CATEGORY(LogDabdabaPlatform);

DABDABA_REGISTER_CONTENT_TABLE("DeviceTiers", FDabdabaDeviceTierRow, "DeviceTiers.json");

IDabdabaPlatformBridge* GetDabdabaPlatformBridge()
{
#if DABDABA_HAS_PLATFORM_BRIDGE
	return FDabdabaPlatformModule::IsAvailable() ? &FDabdabaPlatformModule::GetBridge() : nullptr;
#else
	return nullptr;
#endif
}
