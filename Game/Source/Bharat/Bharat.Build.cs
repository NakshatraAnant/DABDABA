// Copyright [Working title]. All rights reserved.

using UnrealBuildTool;

public class Bharat : ModuleRules
{
	public Bharat(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;

		// Folder-per-system layout from docs/02_Technical_design.md: includes are written as "Core/...", "Law/...".
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput",
			"NetCore", "DeveloperSettings",
			"GameplayAbilities", "GameplayTags", "GameplayTasks",
			"ChaosVehicles", "ChaosVehiclesCore", "PhysicsCore",
			"AIModule", "NavigationSystem", "StateTreeModule", "GameplayStateTreeModule",
			"ModularGameplay",
			"UMG", "Slate", "SlateCore", "CommonUI", "CommonInput",
			"HTTP", "Json", "JsonUtilities", "WebSockets",
			"OnlineSubsystem", "OnlineSubsystemUtils", "VoiceChat",
			"Water",
			"BharatRules"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"ApplicationCore", "RenderCore", "RHI", "Projects", "NetworkReplayStreaming", "AudioMixer"
		});

		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "Launch", "AndroidPermission", "BharatPlatform" });
		}
		else if (Target.Type != TargetType.Server)
		{
			// Desktop and editor builds use the same platform API with a logging implementation.
			PrivateDependencyModuleNames.Add("BharatPlatform");
		}

		// Iris replication (docs/02_Technical_design.md, "Networking and servers").
		SetupIrisSupport(Target);

		// Debug console commands ship in every build except Shipping (CLAUDE.md engineering rules).
		PublicDefinitions.Add("BHARAT_WITH_DEBUG_COMMANDS=" + (Target.Configuration == UnrealTargetConfiguration.Shipping ? "0" : "1"));
	}
}
