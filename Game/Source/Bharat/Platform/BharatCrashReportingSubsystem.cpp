// Copyright [Working title]. All rights reserved.

#include "Platform/BharatCrashReportingSubsystem.h"

#include "Engine/GameInstance.h"
#include "Misc/App.h"
#include "Misc/EngineVersion.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/ScopeLock.h"
#include "Platform/BharatConsentSubsystem.h"
#include "Platform/BharatPlatformBridgeAccess.h"

void UBharatCrashReportingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	UBharatConsentSubsystem* Consent = Collection.InitializeDependency<UBharatConsentSubsystem>();
	Super::Initialize(Collection);
	if (Consent)
	{
		Consent->OnConsentChanged.AddDynamic(this, &UBharatCrashReportingSubsystem::HandleConsentChanged);
		HandleConsentChanged(Consent->GetConsent());
	}
	Device = MakeUnique<FBreadcrumbDevice>(this);
	GLog->AddOutputDevice(Device.Get());
	SetKey(TEXT("build"), FApp::GetBuildVersion());
	SetKey(TEXT("engine"), FEngineVersion::Current().ToString());
}

void UBharatCrashReportingSubsystem::Deinitialize()
{
	if (Device)
	{
		GLog->RemoveOutputDevice(Device.Get());
		Device.Reset();
	}
	Super::Deinitialize();
}

void UBharatCrashReportingSubsystem::HandleConsentChanged(const FBharatConsentState& Consent)
{
	const UBharatConsentSubsystem* ConsentSubsystem = GetGameInstance()->GetSubsystem<UBharatConsentSubsystem>();
	bCollecting = ConsentSubsystem && !ConsentSubsystem->NeedsConsent() && Consent.bCrashReports;
}

bool UBharatCrashReportingSubsystem::IsCollecting() const
{
	return bCollecting;
}

void UBharatCrashReportingSubsystem::SetKey(const FString& Key, const FString& Value)
{
#if BHARAT_HAS_PLATFORM_BRIDGE
	// Keys are harmless to set before consent: Crashlytics only uploads once collection is enabled.
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->SetCrashKey(Key, Value);
	}
#endif
}

void UBharatCrashReportingSubsystem::Breadcrumb(const FString& Message)
{
	if (!bCollecting)
	{
		return;
	}
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->CrashLog(Message.Left(512));
	}
#endif
}

void UBharatCrashReportingSubsystem::RecordNonFatal(const FString& Domain, const FString& Message)
{
	if (!bCollecting)
	{
		return;
	}
#if BHARAT_HAS_PLATFORM_BRIDGE
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->RecordNonFatal(Domain, Message.Left(1024));
	}
#endif
}

bool UBharatCrashReportingSubsystem::TakeBreadcrumbBudget()
{
	FScopeLock ScopeLock(&BudgetLock);
	const double Now = FPlatformTime::Seconds();
	if (Now - BudgetWindowStart >= 60.0)
	{
		BudgetWindowStart = Now;
		BudgetUsed = 0;
	}
	return BudgetUsed++ < MaxBreadcrumbsPerMinute;
}

void UBharatCrashReportingSubsystem::FBreadcrumbDevice::Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category)
{
	const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
	if (Level > ELogVerbosity::Warning || !Owner || !Owner->bCollecting || !Owner->TakeBreadcrumbBudget())
	{
		return;
	}
#if BHARAT_HAS_PLATFORM_BRIDGE
	// Crashlytics.log is thread-safe on Android; the desktop bridge only writes to the log, so no game-thread hop.
	if (IBharatPlatformBridge* Bridge = GetBharatPlatformBridge())
	{
		Bridge->CrashLog(FString::Printf(TEXT("[%s] %s"), *Category.ToString(), Message).Left(512));
	}
#endif
}
