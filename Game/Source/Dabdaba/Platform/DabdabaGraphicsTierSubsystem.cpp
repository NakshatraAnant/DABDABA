// Copyright DABDABA. All rights reserved.

#include "Platform/DabdabaGraphicsTierSubsystem.h"

#include "Core/DabdabaContentSubsystem.h"
#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Platform/DabdabaAnalyticsSubsystem.h"
#include "Platform/DabdabaPlatformTypes.h"
#include "Rules/DeviceTierRules.h"

// Registered at load so the values the device profiles set during engine start are kept (unregistered CVars set
// from ini are adopted on registration). Other systems read the caps through UDabdabaGraphicsTierSubsystem.
static TAutoConsoleVariable<int32> CVarDabdabaTier(TEXT("dabdaba.Tier"), 0, TEXT("Graphics tier: 0 Standard, 1 High, 2 Ultra (set by the device profile)."));
static TAutoConsoleVariable<int32> CVarDabdabaMaxNpcs(TEXT("dabdaba.MaxNpcs"), 30, TEXT("Most ambient NPCs simulated near the player on this tier."));
static TAutoConsoleVariable<int32> CVarDabdabaMaxCars(TEXT("dabdaba.MaxCars"), 25, TEXT("Most ambient traffic cars near the player on this tier."));
static TAutoConsoleVariable<float> CVarDabdabaDrawDistanceM(TEXT("dabdaba.DrawDistanceM"), 400.f, TEXT("Draw distance in metres for ambient actors on this tier."));
static TAutoConsoleVariable<int32> CVarDabdabaClothSaree(TEXT("dabdaba.ClothSaree"), 0, TEXT("1 simulates saree and dupatta cloth; 0 uses baked animation."));
static TAutoConsoleVariable<int32> CVarDabdabaUpscaler(TEXT("dabdaba.Upscaler"), 0, TEXT("1 enables Arm ASR / Snapdragon GSR upscaling on this tier."));
static TAutoConsoleVariable<int32> CVarDabdabaAllow60Fps(TEXT("dabdaba.Allow60Fps"), 0, TEXT("1 lets the player pick 60 fps (Ultra only)."));
static TAutoConsoleVariable<int32> CVarDabdabaDrawCallBudget(TEXT("dabdaba.DrawCallBudget"), 200, TEXT("Draw-call budget checked by the perf gate (Tools/PerfBudget)."));
static TAutoConsoleVariable<int32> CVarDabdabaTriangleBudget(TEXT("dabdaba.TriangleBudget"), 400000, TEXT("Triangle budget checked by the perf gate."));
static TAutoConsoleVariable<int32> CVarDabdabaMemoryBudgetMB(TEXT("dabdaba.MemoryBudgetMB"), 1800, TEXT("Memory budget in MB checked by the perf gate."));

namespace
{
	const TCHAR* GraphicsSlot = TEXT("DabdabaGraphics");

	dabdaba::rules::FDeviceTierSpec ToSpec(const FDabdabaDeviceTierRow& Row)
	{
		dabdaba::rules::FDeviceTierSpec Spec;
		Spec.Tier = static_cast<dabdaba::rules::EDeviceTier>(FMath::Clamp(Row.TierIndex, 0, 2));
		Spec.MinRamGb = Row.MinRamGb;
		Spec.BenchmarkMinP10Fps = Row.BenchmarkMinP10Fps;
		for (const FString& Hint : Row.ChipsetHints)
		{
			Spec.ChipsetHints.push_back(TCHAR_TO_UTF8(*Hint));
		}
		return Spec;
	}

	EDabdabaGraphicsTier FromRules(dabdaba::rules::EDeviceTier In)
	{
		return static_cast<EDabdabaGraphicsTier>(FMath::Clamp(static_cast<int32>(In), 0, 2));
	}

	FString TierName(EDabdabaGraphicsTier Tier)
	{
		switch (Tier)
		{
		case EDabdabaGraphicsTier::Ultra: return TEXT("Ultra");
		case EDabdabaGraphicsTier::High: return TEXT("High");
		default: return TEXT("Standard");
		}
	}
}

EDabdabaGraphicsTier UDabdabaGraphicsTierSubsystem::ChooseTier(float RamGb, const FString& Chipset, bool bVulkan, bool bBenchmarkRan, float BenchmarkP10Fps, const TArray<const FDabdabaDeviceTierRow*>& Rows)
{
	std::vector<dabdaba::rules::FDeviceTierSpec> Specs;
	for (const FDabdabaDeviceTierRow* Row : Rows)
	{
		if (Row)
		{
			Specs.push_back(ToSpec(*Row));
		}
	}
	dabdaba::rules::FDeviceFacts Facts;
	Facts.RamGb = RamGb;
	Facts.Chipset = TCHAR_TO_UTF8(*Chipset);
	Facts.bVulkan = bVulkan;
	Facts.bBenchmarkRan = bBenchmarkRan;
	Facts.BenchmarkP10Fps = BenchmarkP10Fps;
	return FromRules(dabdaba::rules::ChooseDeviceTier(Facts, Specs).Tier);
}

void UDabdabaGraphicsTierSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency<UDabdabaContentSubsystem>();
	Super::Initialize(Collection);

	if (const UDabdabaGraphicsSave* Saved = Cast<UDabdabaGraphicsSave>(UGameplayStatics::LoadGameFromSlot(GraphicsSlot, 0)))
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

#if DABDABA_WITH_DEBUG_COMMANDS
	DebugCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("Dabdaba.Platform.Tier"),
		TEXT("Dabdaba.Platform.Tier [auto|standard|high|ultra|bench] - shows or sets the graphics tier"),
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
				else if (const std::optional<dabdaba::rules::EDeviceTier> Parsed = dabdaba::rules::ParseDeviceTier(TCHAR_TO_UTF8(*Args[0])))
				{
					SetManualTier(false, FromRules(*Parsed));
				}
			}
			UE_LOG(LogDabdabaPlatform, Display, TEXT("Tier %s (auto %s, manual %d) npcs=%d cars=%d draw=%.0fm bench p10=%.1f 60fps=%d saver=%d"),
				*TierName(Tier), *TierName(AutomaticTier), Save.ManualTier, GetMaxNpcs(), GetMaxCars(), GetDrawDistanceMeters(),
				Save.BenchmarkP10Fps, Save.bWants60Fps, Save.bBatterySaver);
		}), ECVF_Default);
#endif
}

void UDabdabaGraphicsTierSubsystem::Deinitialize()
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

void UDabdabaGraphicsTierSubsystem::Decide()
{
	const UDabdabaContentSubsystem* Content = GetGameInstance()->GetSubsystem<UDabdabaContentSubsystem>();
	const TArray<const FDabdabaDeviceTierRow*> Rows = Content ? Content->GetAllRows<FDabdabaDeviceTierRow>(TEXT("DeviceTiers")) : TArray<const FDabdabaDeviceTierRow*>();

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
		: static_cast<EDabdabaGraphicsTier>(FMath::Clamp(CVarDabdabaTier.GetValueOnGameThread(), 0, 2));

	int32 ManualTier = Save.ManualTier;
#if !UE_BUILD_SHIPPING
	// The photo-match tool takes pictures of every tier on one machine. This choice is not saved.
	FString Asked;
	if (FParse::Value(FCommandLine::Get(), TEXT("LookTier="), Asked))
	{
		ManualTier = Asked == TEXT("Ultra") ? 2 : (Asked == TEXT("High") ? 1 : 0);
	}
#endif
	const std::optional<dabdaba::rules::EDeviceTier> Manual = ManualTier >= 0
		? std::optional<dabdaba::rules::EDeviceTier>(static_cast<dabdaba::rules::EDeviceTier>(FMath::Clamp(ManualTier, 0, 2)))
		: std::nullopt;
	const EDabdabaGraphicsTier Resolved = FromRules(dabdaba::rules::ResolveTier(static_cast<dabdaba::rules::EDeviceTier>(AutomaticTier), Manual));
	UE_LOG(LogDabdabaPlatform, Log, TEXT("Graphics: RAM %.1f GB, chipset '%s', vulkan %d, bench %d (p10 %.1f) -> auto %s, using %s"),
		RamGb, *Chipset, bVulkan, bBenchValid, Save.BenchmarkP10Fps, *TierName(AutomaticTier), *TierName(Resolved));
	ApplyTier(Resolved);
}

FString UDabdabaGraphicsTierSubsystem::DeviceProfileName(EDabdabaGraphicsTier ForTier) const
{
	if (const UDabdabaContentSubsystem* Content = GetGameInstance()->GetSubsystem<UDabdabaContentSubsystem>())
	{
		for (const FDabdabaDeviceTierRow* Row : Content->GetAllRows<FDabdabaDeviceTierRow>(TEXT("DeviceTiers")))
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

void UDabdabaGraphicsTierSubsystem::ApplyTier(EDabdabaGraphicsTier NewTier)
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
				UE_LOG(LogDabdabaPlatform, Warning, TEXT("Device profile %s not found; keeping %s"), *ProfileName, Active ? *Active->GetName() : TEXT("none"));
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

void UDabdabaGraphicsTierSubsystem::ApplyFrameRate()
{
	const dabdaba::rules::FFrameRatePolicy Policy = dabdaba::rules::FrameRatePolicy(static_cast<dabdaba::rules::EDeviceTier>(Tier),
		CVarDabdabaAllow60Fps.GetValueOnGameThread() != 0, Save.bWants60Fps, Save.bBatterySaver);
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

int32 UDabdabaGraphicsTierSubsystem::GetMaxNpcs() const
{
	return CVarDabdabaMaxNpcs.GetValueOnGameThread();
}

int32 UDabdabaGraphicsTierSubsystem::GetMaxCars() const
{
	return CVarDabdabaMaxCars.GetValueOnGameThread();
}

float UDabdabaGraphicsTierSubsystem::GetDrawDistanceMeters() const
{
	return CVarDabdabaDrawDistanceM.GetValueOnGameThread();
}

bool UDabdabaGraphicsTierSubsystem::Can60Fps() const
{
	return Tier == EDabdabaGraphicsTier::Ultra && CVarDabdabaAllow60Fps.GetValueOnGameThread() != 0;
}

void UDabdabaGraphicsTierSubsystem::SetManualTier(bool bAutomatic, EDabdabaGraphicsTier NewTier)
{
	Save.ManualTier = bAutomatic ? -1 : static_cast<int32>(NewTier);
	Persist();
	Decide();
}

void UDabdabaGraphicsTierSubsystem::SetWants60Fps(bool bWants)
{
	Save.bWants60Fps = bWants;
	Persist();
	ApplyFrameRate();
}

void UDabdabaGraphicsTierSubsystem::SetBatterySaver(bool bEnabled)
{
	Save.bBatterySaver = bEnabled;
	Persist();
	ApplyFrameRate();
}

bool UDabdabaGraphicsTierSubsystem::NeedsBenchmark() const
{
	return !IsRunningDedicatedServer() && (!Save.bBenchmarkDone || Save.BenchmarkBuild != FApp::GetBuildVersion());
}

void UDabdabaGraphicsTierSubsystem::RunBenchmark()
{
	if (IsBenchmarkRunning() || IsRunningDedicatedServer())
	{
		return;
	}
	BenchmarkFrames.Reset();
	BenchmarkElapsed = 0.0;
	BenchmarkHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UDabdabaGraphicsTierSubsystem::TickBenchmark));
	UE_LOG(LogDabdabaPlatform, Log, TEXT("Graphics benchmark started (%.0f s)"), BenchmarkSeconds);
}

bool UDabdabaGraphicsTierSubsystem::TickBenchmark(float DeltaSeconds)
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

void UDabdabaGraphicsTierSubsystem::FinishBenchmark()
{
	BenchmarkHandle.Reset();
	const std::vector<double> Frames(BenchmarkFrames.GetData(), BenchmarkFrames.GetData() + BenchmarkFrames.Num());
	const dabdaba::rules::FBenchmarkStats Stats = dabdaba::rules::ComputeBenchmarkStats(Frames);
	Save.bBenchmarkDone = true;
	Save.BenchmarkP10Fps = static_cast<float>(Stats.P10Fps);
	Save.BenchmarkMedianFps = static_cast<float>(Stats.MedianFps);
	Save.BenchmarkBuild = FApp::GetBuildVersion();
	Persist();
	UE_LOG(LogDabdabaPlatform, Log, TEXT("Graphics benchmark: %d frames, median %.1f fps, p10 %.1f fps"), Stats.Samples, Stats.MedianFps, Stats.P10Fps);
	if (UDabdabaAnalyticsSubsystem* Analytics = GetGameInstance()->GetSubsystem<UDabdabaAnalyticsSubsystem>())
	{
		Analytics->LogEvent(TEXT("graphics_benchmark"), {{TEXT("p10"), FString::FromInt(FMath::RoundToInt(Stats.P10Fps))}, {TEXT("median"), FString::FromInt(FMath::RoundToInt(Stats.MedianFps))}});
	}
	Decide();
}

void UDabdabaGraphicsTierSubsystem::Persist() const
{
	UDabdabaGraphicsSave* Data = Cast<UDabdabaGraphicsSave>(UGameplayStatics::CreateSaveGameObject(UDabdabaGraphicsSave::StaticClass()));
	Data->bBenchmarkDone = Save.bBenchmarkDone;
	Data->BenchmarkP10Fps = Save.BenchmarkP10Fps;
	Data->BenchmarkMedianFps = Save.BenchmarkMedianFps;
	Data->ManualTier = Save.ManualTier;
	Data->bWants60Fps = Save.bWants60Fps;
	Data->bBatterySaver = Save.bBatterySaver;
	Data->BenchmarkBuild = Save.BenchmarkBuild;
	UGameplayStatics::SaveGameToSlot(Data, GraphicsSlot, 0);
}
