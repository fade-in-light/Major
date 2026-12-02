// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoCAD : ModuleRules
{
	public ScenoCAD(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "ScenoCore", "XmlParser" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Projects", "ScenoData" });

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "FileUtilities" });
		}
	}
}
