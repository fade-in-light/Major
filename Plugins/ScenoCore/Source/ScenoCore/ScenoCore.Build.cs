// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ScenoCore : ModuleRules
{
	public ScenoCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "Projects", "Slate", "SlateCore"
		});

		// Sockets / NetCore : stack reseau DMX (sACN / Art-Net, etape 08) et tracking (etape 10).
		// RenderCore / RHI : mise a jour des textures video dynamiques (etape 10).
		// LiveLinkInterface : publication des poses de trackers comme sujets Live Link (etape 10).
		// LiveLinkComponents : banc de consommation par un ULiveLinkComponentController (etape 10).
		// Json : preferences utilisateur (etape 08, `FScenoSettings`).
		PrivateDependencyModuleNames.AddRange(new string[] { "Sockets", "NetCore", "RenderCore", "RHI", "LiveLinkInterface", "LiveLinkComponents", "Json" });

		// Carte de test de l'etape 10 : ecrite par l'editeur uniquement.
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "LevelEditor" });
		}
	}
}
