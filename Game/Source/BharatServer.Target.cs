// Copyright [Working title]. All rights reserved.

using UnrealBuildTool;

public class BharatServerTarget : TargetRules
{
	public BharatServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "BharatRules", "Bharat" });
		// Dedicated servers run headless on Edgegap Linux hosts.
		bUseLoggingInShipping = true;
	}
}
