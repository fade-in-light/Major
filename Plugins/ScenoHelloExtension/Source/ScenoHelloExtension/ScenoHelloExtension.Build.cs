// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoHelloExtension : ModuleRules
{
	public ScenoHelloExtension(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject" });

		PrivateDependencyModuleNames.AddRange(new string[] { "ScenoCore" });
	}
}
