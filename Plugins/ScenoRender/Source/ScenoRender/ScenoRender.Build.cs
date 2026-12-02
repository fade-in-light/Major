// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoRender : ModuleRules
{
	public ScenoRender(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"RenderCore",
			"RHI",
			"ScenoCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { "Projects" });
	}
}
