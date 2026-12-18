// Copyright [Working title]. All rights reserved.
//
// The BharatPlatform plugin is not part of the dedicated server target (Bharat.Build.cs), so Platform code reaches it
// only through this header: on the server the bridge is simply absent and every subsystem falls back to local logic.

#pragma once

#include "CoreMinimal.h"

#define BHARAT_HAS_PLATFORM_BRIDGE (!UE_SERVER)

#if BHARAT_HAS_PLATFORM_BRIDGE
#include "BharatPlatformBridge.h"
#else
class IBharatPlatformBridge;
#endif

/** The platform bridge, or nullptr on the dedicated server or before the plugin module started. */
IBharatPlatformBridge* GetBharatPlatformBridge();
