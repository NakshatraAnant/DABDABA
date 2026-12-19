// Copyright DABDABA. All rights reserved.
//
// The DabdabaPlatform plugin is not part of the dedicated server target (Dabdaba.Build.cs), so Platform code reaches it
// only through this header: on the server the bridge is simply absent and every subsystem falls back to local logic.

#pragma once

#include "CoreMinimal.h"

#define DABDABA_HAS_PLATFORM_BRIDGE (!UE_SERVER)

#if DABDABA_HAS_PLATFORM_BRIDGE
#include "DabdabaPlatformBridge.h"
#else
class IDabdabaPlatformBridge;
#endif

/** The platform bridge, or nullptr on the dedicated server or before the plugin module started. */
IDabdabaPlatformBridge* GetDabdabaPlatformBridge();
