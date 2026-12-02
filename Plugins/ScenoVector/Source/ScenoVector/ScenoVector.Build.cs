// Copyright Epic Games, Inc. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

public class ScenoVector : ModuleRules
{
	public ScenoVector(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// ScenoData : fixtures et cables lus depuis la base unifiee (etape 11).
		// XmlParser : lecture des symboles SVG. Projects : resolution du dossier du plugin.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "Projects", "XmlParser", "ScenoCore", "ScenoData"
		});

		// Les symboles SVG sont lus a l'execution : ils suivent le plugin dans le build.
		string SymbolsDir = Path.Combine(ModuleDirectory, "..", "..", "Content", "Symbols");
		foreach (string File in Directory.GetFiles(SymbolsDir, "*.svg"))
		{
			RuntimeDependencies.Add(File);
		}
	}
}
