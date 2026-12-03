// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoViewport : ModuleRules
{
	public ScenoViewport(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Module runtime : ni UnrealEd ni LevelEditor, pour que le viewport existe aussi en jeu.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore",
			"ApplicationCore", "ScenoData", "ScenoCAD", "ImageWrapper", "SQLiteCore",
			"Json", "JsonUtilities", "RenderCore"
		});
	}
}
