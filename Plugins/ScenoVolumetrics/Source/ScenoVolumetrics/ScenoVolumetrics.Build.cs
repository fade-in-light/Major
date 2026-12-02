// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoVolumetrics : ModuleRules
{
	public ScenoVolumetrics(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"Niagara",
			"ScenoCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"RenderCore",
			"RHI",
			"Projects"
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"UnrealEd",
				"LevelEditor",
				"MaterialEditor",
				"NiagaraEditor",
				"Sequencer"
			});
		}
	}
}
