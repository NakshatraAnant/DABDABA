// Copyright DABDABA. All rights reserved.

using System.IO;
using UnrealBuildTool;

public class DabdabaPlatform : ModuleRules
{
	public DabdabaPlatform(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
		PrivateDependencyModuleNames.AddRange(new string[] { "CoreUObject", "Engine", "Json", "Projects" });

		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			PrivateDependencyModuleNames.Add("Launch");
			// Adds the Firebase, Play Integrity, Age Signals and Mobile Ads libraries through Gradle and the Java bridge
			// methods to GameActivity.
			AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(ModuleDirectory, "DabdabaPlatform_UPL.xml"));
			PrivateDefinitions.Add("DABDABA_PLATFORM_ANDROID=1");
		}
		else
		{
			PrivateDefinitions.Add("DABDABA_PLATFORM_ANDROID=0");
		}

		// Desktop fakes (rewarded ad simulation, local remote-config file) are never compiled into Shipping.
		PrivateDefinitions.Add("DABDABA_PLATFORM_ALLOW_FAKES=" + (Target.Configuration == UnrealTargetConfiguration.Shipping ? "0" : "1"));
	}
}
