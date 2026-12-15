// Copyright [Working title]. All rights reserved.

using UnrealBuildTool;

public class BharatTarget : TargetRules
{
	public BharatTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "BharatRules", "Bharat" });
	}
}
