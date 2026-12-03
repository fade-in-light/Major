// Copyright Epic Games, Inc. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

public class ScenoData : ModuleRules
{
	public ScenoData(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// SQLiteCore : acces SQLite (mode WAL, requetes preparees).
		// Projects : chemin du plugin pour resoudre le dossier des migrations.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "Projects", "SQLiteCore", "ScenoCore"
		});
		PrivateDependencyModuleNames.Add("Json");

		// Les migrations sont lues a l'execution : elles suivent le plugin dans le build.
		string MigrationsDir = Path.Combine(ModuleDirectory, "Private", "Db", "Migrations");
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "001_init.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "002_add_inventory_condition.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "003_add_revision.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "004_add_state.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "005_units_meters.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "006_add_layer_color_lock.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "007_add_groups.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "008_add_accessories.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "009_add_cabling.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "010_add_viewport_camera.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "011_add_fixture_type_metadata.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "012_add_collaboration.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "013_add_cable_label.sql"));
		RuntimeDependencies.Add(Path.Combine(MigrationsDir, "014_add_checklists.sql"));
	}
}
