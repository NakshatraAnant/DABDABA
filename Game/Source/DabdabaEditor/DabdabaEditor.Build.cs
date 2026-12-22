// Copyright DABDABA. All rights reserved.

using UnrealBuildTool;

public class DabdabaEditor : ModuleRules
{
	public DabdabaEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		PublicIncludePaths.Add(ModuleDirectory);

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "UnrealEd", "Json", "JsonUtilities", "AssetTools", "AssetRegistry",
			"Landscape", "LandscapeEditor", "Foliage", "WorldPartitionEditor", "DataLayerEditor", "PCG", "Water",
			"EditorScriptingUtilities", "PythonScriptPlugin", "Projects", "ToolMenus", "Slate", "SlateCore",
			"MeshDescription", "StaticMeshDescription", "AnimGraph", "AnimGraphRuntime", "BlueprintGraph", "Dabdaba", "DabdabaRules"
		});
	}
}
