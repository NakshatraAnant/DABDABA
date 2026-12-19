// Copyright DABDABA. All rights reserved.

#include "Platform/DabdabaCrashReportingSubsystem.h"

#include "Engine/GameInstance.h"
#include "Misc/App.h"
#include "Misc/EngineVersion.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/ScopeLock.h"
#include "Platform/DabdabaConsentSubsystem.h"
#include "Platform/DabdabaPlatformBridgeAccess.h"

void UDabdabaCrashReportingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	UDabdabaConsentSubsystem* Consent = Collection.InitializeDependency<UDabdabaConsentSubsystem>();
	Super::Initialize(Collection);
	if (Consent)
	{
		Consent->OnConsentChanged.AddDynamic(this, &UDabdabaCrashReportingSubsystem::HandleConsentChanged);
		HandleConsentChanged(Consent->GetConsent());
	}
	Device = MakeUnique<FBreadcrumbDevice>(this);
	GLog->AddOutputDevice(Device.Get());
	SetKey(TEXT("build"), FApp::GetBuildVersion());
	SetKey(TEXT("engine"), FEngineVersion::Current().ToString());
}

void UDabdabaCrashReportingSubsystem::Deinitialize()
{
	if (Device)
	{
		GLog->RemoveOutputDevice(Device.Get());
		Device.Reset();
	}
	Super::Deinitialize();
}

void UDabdabaCrashReportingSubsystem::HandleConsentChanged(const FDabdabaConsentState& Consent)
{
	const UDabdabaConsentSubsystem* ConsentSubsystem = GetGameInstance()->GetSubsystem<UDabdabaConsentSubsystem>();
	bCollecting = ConsentSubsystem && !ConsentSubsystem->NeedsConsent() && Consent.bCrashReports;
}

bool UDabdabaCrashReportingSubsystem::IsCollecting() const
{
	return bCollecting;
}

void UDabdabaCrashReportingSubsystem::SetKey(const FString& Key, const FString& Value)
{
#if DABDABA_HAS_PLATFORM_BRIDGE
	// Keys are harmless to set before consent: Crashlytics only uploads once collection is enabled.
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->SetCrashKey(Key, Value);
	}
#endif
}

void UDabdabaCrashReportingSubsystem::Breadcrumb(const FString& Message)
{
	if (!bCollecting)
	{
		return;
	}
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->CrashLog(Message.Left(512));
	}
#endif
}

void UDabdabaCrashReportingSubsystem::RecordNonFatal(const FString& Domain, const FString& Message)
{
	if (!bCollecting)
	{
		return;
	}
#if DABDABA_HAS_PLATFORM_BRIDGE
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->RecordNonFatal(Domain, Message.Left(1024));
	}
#endif
}

bool UDabdabaCrashReportingSubsystem::TakeBreadcrumbBudget()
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

void UDabdabaCrashReportingSubsystem::FBreadcrumbDevice::Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category)
{
	const ELogVerbosity::Type Level = static_cast<ELogVerbosity::Type>(Verbosity & ELogVerbosity::VerbosityMask);
	if (Level > ELogVerbosity::Warning || !Owner || !Owner->bCollecting || !Owner->TakeBreadcrumbBudget())
	{
		return;
	}
#if DABDABA_HAS_PLATFORM_BRIDGE
	// Crashlytics.log is thread-safe on Android; the desktop bridge only writes to the log, so no game-thread hop.
	if (IDabdabaPlatformBridge* Bridge = GetDabdabaPlatformBridge())
	{
		Bridge->CrashLog(FString::Printf(TEXT("[%s] %s"), *Category.ToString(), Message).Left(512));
	}
#endif
}
