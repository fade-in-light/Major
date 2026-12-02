// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoPhotometry : ModuleRules
{
	public ScenoPhotometry(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "ScenoCore", "ScenoData"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Json", "JsonUtilities"
		});

		if (Target.bBuildEditor)
		{
			// Generation de M_ScenoFalseColor par les API d'edition (meme voie que l'etape 06).
			PrivateDependencyModuleNames.AddRange(new string[]
			{
				"UnrealEd", "MaterialEditor"
			});
		}
	}
}
