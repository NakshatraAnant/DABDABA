// Copyright [Working title]. All rights reserved.

#include "BharatPlatformModule.h"

#include "BharatPlatformBridge.h"
#include "BharatPlatformBridgeDesktop.h"
#include "Modules/ModuleManager.h"

#if BHARAT_PLATFORM_ANDROID
#include "Android/BharatPlatformBridgeAndroid.h"
#endif

DEFINE_LOG_CATEGORY(LogBharatPlatformBridge);

void FBharatPlatformModule::StartupModule()
{
#if BHARAT_PLATFORM_ANDROID
	Bridge = MakeUnique<FBharatPlatformBridgeAndroid>();
#else
	Bridge = MakeUnique<FBharatPlatformBridgeDesktop>();
#endif
	UE_LOG(LogBharatPlatformBridge, Log, TEXT("Platform bridge: %s"), *Bridge->GetPlatformName());
}

void FBharatPlatformModule::ShutdownModule()
{
	Bridge.Reset();
}

IBharatPlatformBridge& FBharatPlatformModule::GetBridge()
{
	FBharatPlatformModule& Module = FModuleManager::LoadModuleChecked<FBharatPlatformModule>(TEXT("BharatPlatform"));
	check(Module.Bridge.IsValid());
	return *Module.Bridge;
}

bool FBharatPlatformModule::IsAvailable()
{
	const FBharatPlatformModule* Module = FModuleManager::GetModulePtr<FBharatPlatformModule>(TEXT("BharatPlatform"));
	return Module && Module->Bridge.IsValid();
}

IMPLEMENT_MODULE(FBharatPlatformModule, BharatPlatform)
