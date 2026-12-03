// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoUI : ModuleRules
{
	public ScenoUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate", "SlateCore", "InputCore", "EditorStyle", "ToolMenus", "UnrealEd",
			"LevelEditor", "Projects", "Json", "JsonUtilities",
			"ScenoCore", "ScenoData", "ScenoLayout", "ScenoMarket", "ScenoPhotometry", "ScenoRigging",
			"ScenoVector", "ScenoViewport"
		});
	}
}

