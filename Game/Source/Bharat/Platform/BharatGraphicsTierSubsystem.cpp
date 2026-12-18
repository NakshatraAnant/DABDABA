// Copyright [Working title]. All rights reserved.

#include "Platform/BharatGraphicsTierSubsystem.h"

#include "Core/BharatContentSubsystem.h"
#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Platform/BharatAnalyticsSubsystem.h"
#include "Platform/BharatPlatformTypes.h"
#include "Rules/DeviceTierRules.h"

// Registered at load so the values the device profiles set during engine start are kept (unregistered CVars set
// from ini are adopted on registration). Other systems read the caps through UBharatGraphicsTierSubsystem.
static TAutoConsoleVariable<int32> CVarBharatTier(TEXT("bharat.Tier"), 0, TEXT("Graphics tier: 0 Standard, 1 High, 2 Ultra (set by the device profile)."));
static TAutoConsoleVariable<int32> CVarBharatMaxNpcs(TEXT("bharat.MaxNpcs"), 30, TEXT("Most ambient NPCs simulated near the player on this tier."));
static TAutoConsoleVariable<int32> CVarBharatMaxCars(TEXT("bharat.MaxCars"), 25, TEXT("Most ambient traffic cars near the player on this tier."));
static TAutoConsoleVariable<float> CVarBharatDrawDistanceM(TEXT("bharat.DrawDistanceM"), 400.f, TEXT("Draw distance in metres for ambient actors on this tier."));
static TAutoConsoleVariable<int32> CVarBharatClothSaree(TEXT("bharat.ClothSaree"), 0, TEXT("1 simulates saree and dupatta cloth; 0 uses baked animation."));
static TAutoConsoleVariable<int32> CVarBharatUpscaler(TEXT("bharat.Upscaler"), 0, TEXT("1 enables Arm ASR / Snapdragon GSR upscaling on this tier."));
static TAutoConsoleVariable<int32> CVarBharatAllow60Fps(TEXT("bharat.Allow60Fps"), 0, TEXT("1 lets the player pick 60 fps (Ultra only)."));
static TAutoConsoleVariable<int32> CVarBharatDrawCallBudget(TEXT("bharat.DrawCallBudget"), 200, TEXT("Draw-call budget checked by the perf gate (Tools/PerfBudget)."));
static TAutoConsoleVariable<int32> CVarBharatTriangleBudget(TEXT("bharat.TriangleBudget"), 400000, TEXT("Triangle budget checked by the perf gate."));
static TAutoConsoleVariable<int32> CVarBharatMemoryBudgetMB(TEXT("bharat.MemoryBudgetMB"), 1800, TEXT("Memory budget in MB checked by the perf gate."));

namespace
{
	const TCHAR* GraphicsSlot = TEXT("BharatGraphics");

	bharat::rules::FDeviceTierSpec ToSpec(const FBharatDeviceTierRow& Row)
	{
		bharat::rules::FDeviceTierSpec Spec;
		Spec.Tier = static_cast<bharat::rules::EDeviceTier>(FMath::Clamp(Row.TierIndex, 0, 2));
		Spec.MinRamGb = Row.MinRamGb;
		Spec.BenchmarkMinP10Fps = Row.BenchmarkMinP10Fps;
		for (const FString& Hint : Row.ChipsetHints)
		{
			Spec.ChipsetHints.push_back(TCHAR_TO_UTF8(*Hint));
		}
		return Spec;
	}

	EBharatGraphicsTier FromRules(bharat::rules::EDeviceTier In)
	{
		return static_cast<EBharatGraphicsTier>(FMath::Clamp(static_cast<int32>(In), 0, 2));
	}

	FString TierName(EBharatGraphicsTier Tier)
	{
		switch (Tier)
		{
		case EBharatGraphicsTier::Ultra: return TEXT("Ultra");
		case EBharatGraphicsTier::High: return TEXT("High");
		default: return TEXT("Standard");
		}
	}
}

EBharatGraphicsTier UBharatGraphicsTierSubsystem::ChooseTier(float RamGb, const FString& Chipset, bool bVulkan, bool bBenchmarkRan, float BenchmarkP10Fps, const TArray<const FBharatDeviceTierRow*>& Rows)
{
	std::vector<bharat::rules::FDeviceTierSpec> Specs;
	for (const FBharatDeviceTierRow* Row : Rows)
	{
		if (Row)
		{
			Specs.push_back(ToSpec(*Row));
		}
	}
	bharat::rules::FDeviceFacts Facts;
	Facts.RamGb = RamGb;
	Facts.Chipset = TCHAR_TO_UTF8(*Chipset);
	Facts.bVulkan = bVulkan;
	Facts.bBenchmarkRan = bBenchmarkRan;
	Facts.BenchmarkP10Fps = BenchmarkP10Fps;
	return FromRules(bharat::rules::ChooseDeviceTier(Facts, Specs).Tier);
}

void UBharatGraphicsTierSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UBharatContentSubsystem>();
	Super::Initialize(Collection);

	if (const UBharatGraphicsSave* Saved = Cast<UBharatGraphicsSave>(UGameplayStatics::LoadGameFromSlot(GraphicsSlot, 0)))
	{
		Save.bBenchmarkDone = Saved->bBenchmarkDone;
		Save.BenchmarkP10Fps = Saved->BenchmarkP10Fps;
		Save.BenchmarkMedianFps = Saved->BenchmarkMedianFps;
		Save.ManualTier = Saved->ManualTier;
		Save.bWants60Fps = Saved->bWants60Fps;
		Save.bBatterySaver = Saved->bBatterySaver;
		Save.BenchmarkBuild = Saved->BenchmarkBuild;
	}
	if (const IConsoleVariable* ScreenPercentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
	{
		BaseScreenPercentage = ScreenPercentage->GetFloat();
	}
	Decide();

#if BHARAT_WITH_DEBUG_COMMANDS
	DebugCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("Bharat.Platform.Tier"),
		TEXT("Bharat.Platform.Tier [auto|standard|high|ultra|bench] - shows or sets the graphics tier"),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			if (Args.Num() > 0)
			{
				if (Args[0] == TEXT("auto"))
				{
					SetManualTier(true, Tier);
				}
				else if (Args[0] == TEXT("bench"))
				{
					RunBenchmark();
				}
				else if (const std::optional<bharat::rules::EDeviceTier> Parsed = bharat::rules::ParseDeviceTier(TCHAR_TO_UTF8(*Args[0])))
				{
					SetManualTier(false, FromRules(*Parsed));
				}
			}
			UE_LOG(LogBharatPlatform, Display, TEXT("Tier %s (auto %s, manual %d) npcs=%d cars=%d draw=%.0fm bench p10=%.1f 60fps=%d saver=%d"),
				*TierName(Tier), *TierName(AutomaticTier), Save.ManualTier, GetMaxNpcs(), GetMaxCars(), GetDrawDistanceMeters(),
				Save.BenchmarkP10Fps, Save.bWants60Fps, Save.bBatterySaver);
		}), ECVF_Default);
#endif
}

void UBharatGraphicsTierSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(BenchmarkHandle);
	BenchmarkHandle.Reset();
	if (DebugCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(DebugCommand);
		DebugCommand = nullptr;
	}
	Super::Deinitialize();
}

void UBharatGraphicsTierSubsystem::Decide()
{
	const UBharatContentSubsystem* Content = GetGameInstance()->GetSubsystem<UBharatContentSubsystem>();
	const TArray<const FBharatDeviceTierRow*> Rows = Content ? Content->GetAllRows<FBharatDeviceTierRow>(TEXT("DeviceTiers")) : TArray<const FBharatDeviceTierRow*>();

	const float RamGb = static_cast<float>(FPlatformMemory::GetConstants().TotalPhysicalGB);
	FString Chipset = FPlatformMisc::GetCPUChipset();
	if (Chipset.IsEmpty() || Chipset == TEXT("Unknown"))
	{
		Chipset = FPlatformMisc::GetCPUBrand();
	}
	const bool bVulkan = !PLATFORM_ANDROID || FApp::GetGraphicsRHI().Contains(TEXT("Vulkan"));
	const bool bBenchValid = Save.bBenchmarkDone && Save.BenchmarkBuild == FApp::GetBuildVersion();

	AutomaticTier = Rows.Num() > 0
		? ChooseTier(RamGb, Chipset, bVulkan, bBenchValid, Save.BenchmarkP10Fps, Rows)
		: static_cast<EBharatGraphicsTier>(FMath::Clamp(CVarBharatTier.GetValueOnGameThread(), 0, 2));

	const std::optional<bharat::rules::EDeviceTier> Manual = Save.ManualTier >= 0
		? std::optional<bharat::rules::EDeviceTier>(static_cast<bharat::rules::EDeviceTier>(FMath::Clamp(Save.ManualTier, 0, 2)))
		: std::nullopt;
	const EBharatGraphicsTier Resolved = FromRules(bharat::rules::ResolveTier(static_cast<bharat::rules::EDeviceTier>(AutomaticTier), Manual));
	UE_LOG(LogBharatPlatform, Log, TEXT("Graphics: RAM %.1f GB, chipset '%s', vulkan %d, bench %d (p10 %.1f) -> auto %s, using %s"),
		RamGb, *Chipset, bVulkan, bBenchValid, Save.BenchmarkP10Fps, *TierName(AutomaticTier), *TierName(Resolved));
	ApplyTier(Resolved);
}

FString UBharatGraphicsTierSubsystem::DeviceProfileName(EBharatGraphicsTier ForTier) const
{
	if (const UBharatContentSubsystem* Content = GetGameInstance()->GetSubsystem<UBharatContentSubsystem>())
	{
		for (const FBharatDeviceTierRow* Row : Content->GetAllRows<FBharatDeviceTierRow>(TEXT("DeviceTiers")))
		{
			if (Row && Row->TierIndex == static_cast<int32>(ForTier) && !Row->DeviceProfile.IsEmpty())
			{
				// The table names the Android profile; desktop builds use the matching Windows profile.
				return PLATFORM_ANDROID ? Row->DeviceProfile : Row->DeviceProfile.Replace(TEXT("Android_"), TEXT("Windows_"));
			}
		}
	}
	return FString::Printf(TEXT("%s_%s"), PLATFORM_ANDROID ? TEXT("Android") : TEXT("Windows"), *TierName(ForTier));
}

void UBharatGraphicsTierSubsystem::ApplyTier(EBharatGraphicsTier NewTier)
{
	const bool bChanged = NewTier != Tier;
	Tier = NewTier;
	if (!IsRunningDedicatedServer() && !GIsAutomationTesting)
	{
		UDeviceProfileManager& Manager = UDeviceProfileManager::Get();
		const FString ProfileName = DeviceProfileName(NewTier);
		UDeviceProfile* Active = Manager.GetActiveProfile();
		if (!Active || Active->GetName() != ProfileName)
		{
			if (UDeviceProfile* Profile = Manager.FindProfile(ProfileName, /*bCreateOnFail*/ false))
			{
				Manager.SetOverrideDeviceProfile(Profile);
			}
			else
			{
				UE_LOG(LogBharatPlatform, Warning, TEXT("Device profile %s not found; keeping %s"), *ProfileName, Active ? *Active->GetName() : TEXT("none"));
			}
		}
		if (const IConsoleVariable* ScreenPercentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
		{
			BaseScreenPercentage = ScreenPercentage->GetFloat();
		}
		ApplyFrameRate();
	}
	if (bChanged)
	{
		OnTierChanged.Broadcast(Tier);
	}
}

void UBharatGraphicsTierSubsystem::ApplyFrameRate()
{
	const bharat::rules::FFrameRatePolicy Policy = bharat::rules::FrameRatePolicy(static_cast<bharat::rules::EDeviceTier>(Tier),
		CVarBharatAllow60Fps.GetValueOnGameThread() != 0, Save.bWants60Fps, Save.bBatterySaver);
	if (IConsoleVariable* MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
	{
		MaxFps->Set(static_cast<float>(Policy.MaxFps), ECVF_SetByGameSetting);
	}
	if (IConsoleVariable* ScreenPercentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
	{
		ScreenPercentage->Set(BaseScreenPercentage * static_cast<float>(Policy.ScreenPercentageScale), ECVF_SetByGameSetting);
	}
	if (IConsoleVariable* Effects = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.EffectsQuality")); Effects && Policy.bReduceEffects)
	{
		Effects->Set(0, ECVF_SetByGameSetting);
	}
}

int32 UBharatGraphicsTierSubsystem::GetMaxNpcs() const
{
	return CVarBharatMaxNpcs.GetValueOnGameThread();
}

int32 UBharatGraphicsTierSubsystem::GetMaxCars() const
{
	return CVarBharatMaxCars.GetValueOnGameThread();
}

float UBharatGraphicsTierSubsystem::GetDrawDistanceMeters() const
{
	return CVarBharatDrawDistanceM.GetValueOnGameThread();
}

bool UBharatGraphicsTierSubsystem::Can60Fps() const
{
	return Tier == EBharatGraphicsTier::Ultra && CVarBharatAllow60Fps.GetValueOnGameThread() != 0;
}

void UBharatGraphicsTierSubsystem::SetManualTier(bool bAutomatic, EBharatGraphicsTier NewTier)
{
	Save.ManualTier = bAutomatic ? -1 : static_cast<int32>(NewTier);
	Persist();
	Decide();
}

void UBharatGraphicsTierSubsystem::SetWants60Fps(bool bWants)
{
	Save.bWants60Fps = bWants;
	Persist();
	ApplyFrameRate();
}

void UBharatGraphicsTierSubsystem::SetBatterySaver(bool bEnabled)
{
	Save.bBatterySaver = bEnabled;
	Persist();
	ApplyFrameRate();
}

bool UBharatGraphicsTierSubsystem::NeedsBenchmark() const
{
	return !IsRunningDedicatedServer() && (!Save.bBenchmarkDone || Save.BenchmarkBuild != FApp::GetBuildVersion());
}

void UBharatGraphicsTierSubsystem::RunBenchmark()
{
	if (IsBenchmarkRunning() || IsRunningDedicatedServer())
	{
		return;
	}
	BenchmarkFrames.Reset();
	BenchmarkElapsed = 0.0;
	BenchmarkHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBharatGraphicsTierSubsystem::TickBenchmark));
	UE_LOG(LogBharatPlatform, Log, TEXT("Graphics benchmark started (%.0f s)"), BenchmarkSeconds);
}

bool UBharatGraphicsTierSubsystem::TickBenchmark(float DeltaSeconds)
{
	// The first second warms shaders and streaming, so it is not measured.
	BenchmarkElapsed += DeltaSeconds;
	if (BenchmarkElapsed > 1.0)
	{
		BenchmarkFrames.Add(FApp::GetDeltaTime());
	}
	if (BenchmarkElapsed >= BenchmarkSeconds)
	{
		FinishBenchmark();
		return false;
	}
	return true;
}

void UBharatGraphicsTierSubsystem::FinishBenchmark()
{
	BenchmarkHandle.Reset();
	const std::vector<double> Frames(BenchmarkFrames.GetData(), BenchmarkFrames.GetData() + BenchmarkFrames.Num());
	const bharat::rules::FBenchmarkStats Stats = bharat::rules::ComputeBenchmarkStats(Frames);
	Save.bBenchmarkDone = true;
	Save.BenchmarkP10Fps = static_cast<float>(Stats.P10Fps);
	Save.BenchmarkMedianFps = static_cast<float>(Stats.MedianFps);
	Save.BenchmarkBuild = FApp::GetBuildVersion();
	Persist();
	UE_LOG(LogBharatPlatform, Log, TEXT("Graphics benchmark: %d frames, median %.1f fps, p10 %.1f fps"), Stats.Samples, Stats.MedianFps, Stats.P10Fps);
	if (UBharatAnalyticsSubsystem* Analytics = GetGameInstance()->GetSubsystem<UBharatAnalyticsSubsystem>())
	{
		Analytics->LogEvent(TEXT("graphics_benchmark"), {{TEXT("p10"), FString::FromInt(FMath::RoundToInt(Stats.P10Fps))}, {TEXT("median"), FString::FromInt(FMath::RoundToInt(Stats.MedianFps))}});
	}
	Decide();
}

void UBharatGraphicsTierSubsystem::Persist() const
{
	UBharatGraphicsSave* Data = Cast<UBharatGraphicsSave>(UGameplayStatics::CreateSaveGameObject(UBharatGraphicsSave::StaticClass()));
	Data->bBenchmarkDone = Save.bBenchmarkDone;
	Data->BenchmarkP10Fps = Save.BenchmarkP10Fps;
	Data->BenchmarkMedianFps = Save.BenchmarkMedianFps;
	Data->ManualTier = Save.ManualTier;
	Data->bWants60Fps = Save.bWants60Fps;
	Data->bBatterySaver = Save.bBatterySaver;
	Data->BenchmarkBuild = Save.BenchmarkBuild;
	UGameplayStatics::SaveGameToSlot(Data, GraphicsSlot, 0);
}
