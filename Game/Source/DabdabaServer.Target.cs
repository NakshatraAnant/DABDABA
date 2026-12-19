// Copyright DABDABA. All rights reserved.

using UnrealBuildTool;

public class DabdabaServerTarget : TargetRules
{
	public DabdabaServerTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Server;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "DabdabaRules", "Dabdaba" });
		// Dedicated servers run headless on Edgegap Linux hosts.
		bUseLoggingInShipping = true;
	}
}
