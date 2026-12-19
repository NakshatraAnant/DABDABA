// Copyright DABDABA. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"
#include "Misc/OutputDevice.h"

#include <atomic>
#include "Platform/DabdabaPlatformTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "DabdabaCrashReportingSubsystem.generated.h"

/**
 * Crashlytics, only with consent. Warnings and errors from the log become breadcrumbs (rate-limited) so a crash report
 * shows what led up to it; tier, server and build are attached as keys.
 */
UCLASS()
class DABDABA_API UDabdabaCrashReportingSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Crash")
	void SetKey(const FString& Key, const FString& Value);

	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Crash")
	void Breadcrumb(const FString& Message);

	/** A handled problem worth seeing in the dashboard (failed purchase validation, corrupt save...). */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Crash")
	void RecordNonFatal(const FString& Domain, const FString& Message);

	UFUNCTION(BlueprintPure, Category = "Dabdaba|Crash")
	bool IsCollecting() const;

	/** At most this many log breadcrumbs per minute, so a log storm cannot flood the device. */
	static constexpr int32 MaxBreadcrumbsPerMinute = 60;

private:
	class FBreadcrumbDevice : public FOutputDevice
	{
	public:
		explicit FBreadcrumbDevice(UDabdabaCrashReportingSubsystem* InOwner) : Owner(InOwner) {}
		virtual void Serialize(const TCHAR* Message, ELogVerbosity::Type Verbosity, const FName& Category) override;
		virtual bool CanBeUsedOnAnyThread() const override { return true; }

	private:
		UDabdabaCrashReportingSubsystem* Owner;
	};

	UFUNCTION()
	void HandleConsentChanged(const FDabdabaConsentState& Consent);

	bool TakeBreadcrumbBudget();

	TUniquePtr<FBreadcrumbDevice> Device;
	FCriticalSection BudgetLock;
	double BudgetWindowStart = 0.0;
	int32 BudgetUsed = 0;
	std::atomic<bool> bCollecting{false};
};
