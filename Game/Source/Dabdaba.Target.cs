// Copyright DABDABA. All rights reserved.

using UnrealBuildTool;

public class DabdabaTarget : TargetRules
{
	public DabdabaTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "DabdabaRules", "Dabdaba" });
	}
}
