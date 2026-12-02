// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoRigging : ModuleRules
{
	public ScenoRigging(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "ScenoData"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Json", "JsonUtilities"
		});
	}
}
