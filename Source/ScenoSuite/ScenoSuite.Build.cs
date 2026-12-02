// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoSuite : ModuleRules
{
	public ScenoSuite(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore" });

		// Le module jeu consomme l'API publique du noyau ScenoCore.
		PrivateDependencyModuleNames.AddRange(new string[] { "ScenoCore" });
	}
}
