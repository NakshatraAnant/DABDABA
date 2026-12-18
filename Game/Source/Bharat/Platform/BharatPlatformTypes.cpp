// Copyright [Working title]. All rights reserved.

#include "Platform/BharatPlatformTypes.h"

#include "Core/BharatContentSubsystem.h"
#include "Platform/BharatPlatformBridgeAccess.h"

#if BHARAT_HAS_PLATFORM_BRIDGE
#include "BharatPlatformModule.h"
#endif

DEFINE_LOG_CATEGORY(LogBharatPlatform);

BHARAT_REGISTER_CONTENT_TABLE("DeviceTiers", FBharatDeviceTierRow, "DeviceTiers.json");

IBharatPlatformBridge* GetBharatPlatformBridge()
{
#if BHARAT_HAS_PLATFORM_BRIDGE
	return FBharatPlatformModule::IsAvailable() ? &FBharatPlatformModule::GetBridge() : nullptr;
#else
	return nullptr;
#endif
}
