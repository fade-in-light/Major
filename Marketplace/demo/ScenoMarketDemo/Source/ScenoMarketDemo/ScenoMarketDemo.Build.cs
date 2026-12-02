// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoMarketDemo : ModuleRules
{
	public ScenoMarketDemo(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ScenoCore" });
	}
}
