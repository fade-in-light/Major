// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoMarket : ModuleRules
{
	public ScenoMarket(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "Projects", "ScenoCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Json", "OpenSSL"
		});

		if (Target.bBuildEditor)
		{
			// Lecture ZIP (non compressee) et installation cote editeur.
			PrivateDependencyModuleNames.AddRange(new string[] { "FileUtilities" });
		}
	}
}
