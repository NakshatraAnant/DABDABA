// Copyright DABDABA. All rights reserved.

using UnrealBuildTool;

public class DabdabaEditorTarget : TargetRules
{
	public DabdabaEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "DabdabaRules", "Dabdaba", "DabdabaEditor" });
	}
}
