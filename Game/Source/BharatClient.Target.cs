// Copyright [Working title]. All rights reserved.

using UnrealBuildTool;

public class BharatClientTarget : TargetRules
{
	public BharatClientTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Client;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "BharatRules", "Bharat" });
	}
}
