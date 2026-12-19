// Copyright DABDABA. All rights reserved.

#include "DabdabaPlatformModule.h"

#include "DabdabaPlatformBridge.h"
#include "DabdabaPlatformBridgeDesktop.h"
#include "Modules/ModuleManager.h"

#if DABDABA_PLATFORM_ANDROID
#include "Android/DabdabaPlatformBridgeAndroid.h"
#endif

DEFINE_LOG_CATEGORY(LogDabdabaPlatformBridge);

void FDabdabaPlatformModule::StartupModule()
{
#if DABDABA_PLATFORM_ANDROID
	Bridge = MakeUnique<FDabdabaPlatformBridgeAndroid>();
#else
	Bridge = MakeUnique<FDabdabaPlatformBridgeDesktop>();
#endif
	UE_LOG(LogDabdabaPlatformBridge, Log, TEXT("Platform bridge: %s"), *Bridge->GetPlatformName());
}

void FDabdabaPlatformModule::ShutdownModule()
{
	Bridge.Reset();
}

IDabdabaPlatformBridge& FDabdabaPlatformModule::GetBridge()
{
	FDabdabaPlatformModule& Module = FModuleManager::LoadModuleChecked<FDabdabaPlatformModule>(TEXT("DabdabaPlatform"));
	check(Module.Bridge.IsValid());
	return *Module.Bridge;
}

bool FDabdabaPlatformModule::IsAvailable()
{
	const FDabdabaPlatformModule* Module = FModuleManager::GetModulePtr<FDabdabaPlatformModule>(TEXT("DabdabaPlatform"));
	return Module && Module->Bridge.IsValid();
}

IMPLEMENT_MODULE(FDabdabaPlatformModule, DabdabaPlatform)
