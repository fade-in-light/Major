// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoApp : ModuleRules
{
	public ScenoApp(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine"
		});

		// Slate : fenetre, docking (FTabManager), style, commandes.
		// EditorStyle : FAppStyle, utilise comme jeu de style parent des commandes.
		// UnrealEd : hebergement de la fenetre dans l'editeur tant que E01 (scission
		// runtime/editeur) n'est pas faite.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate", "SlateCore", "InputCore", "EditorStyle", "ToolMenus", "UnrealEd",
			"Projects", "ScenoCore"
		});
	}
}
