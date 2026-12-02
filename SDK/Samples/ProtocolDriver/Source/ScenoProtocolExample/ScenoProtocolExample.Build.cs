// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoProtocolExample : ModuleRules
{
	public ScenoProtocolExample(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "ScenoCore" });
	}
}
