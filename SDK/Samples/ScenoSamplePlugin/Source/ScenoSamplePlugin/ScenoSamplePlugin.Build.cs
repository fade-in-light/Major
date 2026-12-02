// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoSamplePlugin : ModuleRules
{
	public ScenoSamplePlugin(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject" });

		// Le contrat IScenoExtension est fourni par ScenoCore.
		PrivateDependencyModuleNames.AddRange(new string[] { "ScenoCore" });
	}
}
