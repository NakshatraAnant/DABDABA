// Copyright [Working title]. All rights reserved.

using UnrealBuildTool;

public class BharatEditorTarget : TargetRules
{
	public BharatEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "BharatRules", "Bharat", "BharatEditor" });
	}
}
