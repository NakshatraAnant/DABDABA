// Copyright [Working title]. All rights reserved.

using UnrealBuildTool;

// Engine-free rules library (DECISIONS.md D-003). The rule sources under Public/Rules and Private/Rules
// include only the C++ standard library, so Tests/ can build them natively with g++ and no Unreal Engine.
public class BharatRules : ModuleRules
{
	public BharatRules(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		bUseUnity = false;
		PublicDependencyModuleNames.Add("Core");
		PublicIncludePaths.Add(System.IO.Path.Combine(ModuleDirectory, "Public"));
		// Rules use exceptions nowhere and RTTI nowhere; keep engine defaults.
	}
}
