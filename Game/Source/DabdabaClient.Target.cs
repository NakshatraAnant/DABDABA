// Copyright DABDABA. All rights reserved.

using UnrealBuildTool;

public class DabdabaClientTarget : TargetRules
{
	public DabdabaClientTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Client;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "DabdabaRules", "Dabdaba" });
	}
}
