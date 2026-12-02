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

		// Module Runtime (decision D1) : aucune dependance editeur. Slate suffit pour
		// la fenetre, le docking (FTabManager) et les commandes ; FLayoutSaveRestore
		// vient de Slate et prend un fichier ini quelconque, pas celui de l'editeur.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate", "SlateCore", "InputCore", "Projects", "ScenoCore", "ScenoData",
			// ScenoProjectContext expose FScenoDatabase : le lien a besoin de SQLite.
			"SQLiteCore", "ScenoViewport"
		});

		// Dialogues de fichiers : module de developpement, reserve au build editeur.
		// Hors editeur, les commandes console Sceno.Project.* prennent le relais.
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "DesktopPlatform" });
		}
	}
}
