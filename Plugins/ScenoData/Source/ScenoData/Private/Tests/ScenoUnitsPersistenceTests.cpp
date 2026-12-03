// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace ScenoUnitsPersistenceTest
{
	FString MakeDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	void CleanupDirectory(const FString& Directory)
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	bool CreateBase(FScenoDatabase& Database, FScenoProject& OutProject, FScenoLayer& OutLayer)
	{
		FScenoProjectRepo Projects(Database);
		OutProject.Name = TEXT("Projet unites");
		if (!Projects.Create(OutProject))
		{
			return false;
		}

		OutLayer.ProjectId = OutProject.Id;
		OutLayer.Name = TEXT("Calque unites");

		if (Database.GetSchemaVersion() < 6)
		{
			// Base anterieure a la migration 006 : `layer` n'a ni couleur ni verrou, donc on
			// seme la ligne comme l'ancien code, en SQL brut.
			OutLayer.Id = FString::Printf(TEXT("layer.legacy.%s"),
				*FGuid::NewGuid().ToString(EGuidFormats::Digits));
			const FString Sql = FString::Printf(
				TEXT("INSERT INTO layer (id, project_id, name, visible, sort_order) ")
				TEXT("VALUES ('%s', '%s', '%s', 1, 0);"),
				*OutLayer.Id, *OutLayer.ProjectId, *OutLayer.Name);
			if (!Database.GetHandle().Execute(*Sql))
			{
				return false;
			}
		}
		else
		{
			FScenoLayerRepo Layers(Database);
			if (!Layers.Create(OutLayer))
			{
				return false;
			}
		}

		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.test");
		Type.Name = TEXT("Test Fixture");
		Type.Manufacturer = TEXT("Sceno");
		Type.Footprint = 16;

		FScenoFixtureRepo Fixtures(Database);
		if (Database.GetSchemaVersion() < 11)
		{
			// Base anterieure a la migration 011 : semer le type au format de l'epoque.
			const FString Sql = FString::Printf(
				TEXT("INSERT INTO fixture_type (id, name, manufacturer, gdtf_blob, footprint, modes_json) ")
				TEXT("VALUES ('%s', '%s', '%s', NULL, %d, '');"),
				*Type.Id, *Type.Name, *Type.Manufacturer, Type.Footprint);
			return Database.GetHandle().Execute(*Sql);
		}
		return Fixtures.UpsertType(Type);
	}

	FScenoFixture MakeFixture(const FString& ProjectId, const FString& LayerId, const FVector& LocationCm)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = ProjectId;
		Fixture.LayerId = LayerId;
		Fixture.TypeId = TEXT("type.test");
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1;
		Fixture.Address = 1;
		Fixture.Location = LocationCm;
		Fixture.Rotation = FRotator::ZeroRotator;
		return Fixture;
	}

	/** Lit une colonne numerique brute, sans passer par le repo (donc sans conversion). */
	bool ReadRawColumns(FScenoDatabase& Database, const FString& Id, FVector& OutLocationCm,
		FRotator& OutRotationDeg)
	{
		FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
			TEXT("SELECT pos_x, pos_y, pos_z, rot_yaw FROM fixture WHERE id = :id;"));
		if (!Statement.IsValid())
		{
			return false;
		}

		Statement.SetBindingValueByName(TEXT(":id"), Id);
		float X = 0.f;
		float Y = 0.f;
		float Z = 0.f;
		float Yaw = 0.f;
		const int64 Rows = Statement.Execute([&X, &Y, &Z, &Yaw](const FSQLitePreparedStatement& InStatement)
		{
			InStatement.GetColumnValueByName(TEXT("pos_x"), X);
			InStatement.GetColumnValueByName(TEXT("pos_y"), Y);
			InStatement.GetColumnValueByName(TEXT("pos_z"), Z);
			InStatement.GetColumnValueByName(TEXT("rot_yaw"), Yaw);
			return ESQLitePreparedStatementExecuteRowResult::Continue;
		});

		OutLocationCm = FVector(X, Y, Z);
		OutRotationDeg = FRotator(0.0, Yaw, 0.0);
		return Rows == 1;
	}
}

/**
 * Aller-retour d'une position : le metier ecrit 3,50 m, la base contient 3,5 (metres)
 * et la relecture rend 350 cm pour l'acteur. C'est le critere de l'etape E02.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataPositionRoundTripTest,
	"Sceno.Data.Units.PositionRoundTrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataPositionRoundTripTest::RunTest(const FString& Parameters)
{
	using namespace ScenoUnitsPersistenceTest;

	const FString Directory = MakeDirectory(TEXT("units"));
	const FString Path = Directory / TEXT("units.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		CleanupDirectory(Directory);
		return false;
	}

	FScenoProject Project;
	FScenoLayer Layer;
	TestTrue(TEXT("base de test prete"), CreateBase(Database, Project, Layer));

	FScenoFixtureRepo Fixtures(Database);
	// 3,50 m ; -1,20 m ; 4,00 m exprimes en centimetres Unreal.
	FScenoFixture Fixture = MakeFixture(Project.Id, Layer.Id, FVector(350.0, -120.0, 400.0));
	Fixture.Id.Reset();
	TestTrue(TEXT("fixture ecrite"), Fixtures.Insert(Fixture));

	// Ce que contient reellement la base : des metres, pas des centimetres.
	FVector StoredCm = FVector::ZeroVector;
	FRotator StoredRot = FRotator::ZeroRotator;
	TestTrue(TEXT("ligne brute relue"), ReadRawColumns(Database, Fixture.Id, StoredCm, StoredRot));
	TestTrue(TEXT("pos_x stocke en metres"), FMath::IsNearlyEqual(StoredCm.X, 3.5, 1.e-4));
	TestTrue(TEXT("pos_y stocke en metres"), FMath::IsNearlyEqual(StoredCm.Y, -1.2, 1.e-4));
	TestTrue(TEXT("pos_z stocke en metres"), FMath::IsNearlyEqual(StoredCm.Z, 4.0, 1.e-4));

	// Aller-retour par le repo : la fixture relue est au meme endroit, en centimetres.
	FScenoFixture ReadBack;
	TestTrue(TEXT("fixture relue"), Fixtures.GetById(Fixture.Id, ReadBack));
	TestTrue(TEXT("position aller-retour"),
		ReadBack.Location.Equals(FVector(350.0, -120.0, 400.0), 0.01));
	TestTrue(TEXT("angles inchanges"), ReadBack.Rotation.Equals(FRotator::ZeroRotator, 0.01));

	Database.Close();
	CleanupDirectory(Directory);
	return true;
}

/**
 * Migration 005 : une base v4 contient des centimetres, la v5 les divise par 100.
 * Les angles et le nombre de fixtures ne changent pas.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataUnitsMigrationTest,
	"Sceno.Data.Units.MigrateCentimeters",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataUnitsMigrationTest::RunTest(const FString& Parameters)
{
	using namespace ScenoUnitsPersistenceTest;

	const FString Directory = MakeDirectory(TEXT("units-migrate"));
	const FString Path = Directory / TEXT("v4.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base v4 ouverte"), Database.OpenAtVersion(Path, 4, Error)))
	{
		CleanupDirectory(Directory);
		return false;
	}
	TestEqual(TEXT("version 4"), Database.GetSchemaVersion(), 4);

	FScenoProject Project;
	FScenoLayer Layer;
	TestTrue(TEXT("base de test prete"), CreateBase(Database, Project, Layer));

	// Ligne ecrite a l'ancien format, en centimetres, sans passer par le repo.
	const FString Sql = FString::Printf(
		TEXT("INSERT INTO fixture (id, project_id, layer_id, type_id, dmx_mode, universe, address, ")
		TEXT("pos_x, pos_y, pos_z, rot_pitch, rot_yaw, rot_roll, meta_json) ")
		TEXT("VALUES ('fixture.legacy', '%s', '%s', 'type.test', 'Basic', 1, 1, ")
		TEXT("350.0, 25.0, 400.0, 0.0, 90.0, 0.0, '');"),
		*Project.Id, *Layer.Id);
	TestTrue(TEXT("ligne en centimetres ecrite"), Database.GetHandle().Execute(*Sql));

	FString MigrateError;
	TestTrue(TEXT("migration vers la version logiciel"), Database.Migrate(MigrateError));
	TestEqual(TEXT("version logiciel"),
		Database.GetSchemaVersion(), FScenoDatabase::GetSoftwareSchemaVersion());

	// La migration divise les positions par 100 et laisse les angles tranquilles.
	FVector StoredCm = FVector::ZeroVector;
	FRotator StoredRot = FRotator::ZeroRotator;
	TestTrue(TEXT("ligne migree relue"),
		ReadRawColumns(Database, TEXT("fixture.legacy"), StoredCm, StoredRot));
	TestTrue(TEXT("pos_x migre en metres"), FMath::IsNearlyEqual(StoredCm.X, 3.5, 1.e-4));
	TestTrue(TEXT("pos_y migre en metres"), FMath::IsNearlyEqual(StoredCm.Y, 0.25, 1.e-4));
	TestTrue(TEXT("pos_z migre en metres"), FMath::IsNearlyEqual(StoredCm.Z, 4.0, 1.e-4));
	TestTrue(TEXT("rot_yaw conserve"), FMath::IsNearlyEqual(StoredRot.Yaw, 90.0, 1.e-4));

	// Le repo rend la meme position qu'avant la migration, en centimetres Unreal.
	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture ReadBack;
	TestTrue(TEXT("fixture migree relue"), Fixtures.GetById(TEXT("fixture.legacy"), ReadBack));
	TestTrue(TEXT("position conservee a l'ecran"),
		ReadBack.Location.Equals(FVector(350.0, 25.0, 400.0), 0.01));
	TestTrue(TEXT("angle conserve"), FMath::IsNearlyEqual(ReadBack.Rotation.Yaw, 90.0, 0.01));
	TestEqual(TEXT("aucune fixture perdue"), Fixtures.CountByProject(Project.Id), 1);

	Database.Close();
	CleanupDirectory(Directory);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
