// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "Db/ScenoTransaction.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoInventoryRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "ScenoProjectFile.h"
#include "Binding/ScenoChangeSet.h"
#include "Binding/ScenoFixtureCache.h"
#include "Repo/ScenoChangeApplier.h"
#include "Repo/ScenoStateRepo.h"

namespace
{
	FString MakeTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	void CleanupTestDirectory(const FString& Directory)
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	/** Projet + calque + type, pour les tests qui ont besoin d'une base utilisable. */
	bool CreateTestBase(FScenoDatabase& Database, FScenoProject& OutProject, FScenoLayer& OutLayer)
	{
		FScenoProjectRepo Projects(Database);
		OutProject.Name = TEXT("Projet de test");
		if (!Projects.Create(OutProject))
		{
			return false;
		}

		OutLayer.ProjectId = OutProject.Id;
		OutLayer.Name = TEXT("Calque 1");

		if (Database.GetSchemaVersion() < 6)
		{
			// Base anterieure a la migration 006 : la table `layer` n'a ni couleur ni verrou,
			// donc le repo actuel ne peut pas ecrire. On seme la ligne comme le faisait
			// l'ancien code, en SQL brut.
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
			// Base anterieure a la migration 011 : le repo courant ecrit des colonnes qui
			// n'existent pas encore. On seme la ligne comme l'ancien code, en SQL brut.
			const FString Sql = FString::Printf(
				TEXT("INSERT INTO fixture_type (id, name, manufacturer, gdtf_blob, footprint, modes_json) ")
				TEXT("VALUES ('%s', '%s', '%s', NULL, %d, '');"),
				*Type.Id, *Type.Name, *Type.Manufacturer, Type.Footprint);
			return Database.GetHandle().Execute(*Sql);
		}
		return Fixtures.UpsertType(Type);
	}

	FScenoFixture MakeTestFixture(const FString& ProjectId, const FString& LayerId, int32 Index)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = ProjectId;
		Fixture.LayerId = LayerId;
		Fixture.TypeId = TEXT("type.test");
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1 + (Index / 512);
		Fixture.Address = 1 + (Index % 512);
		Fixture.Location = FVector(100.0 * Index, 250.0, 400.0);
		Fixture.Rotation = FRotator(0.0, 15.0 * Index, 0.0);
		Fixture.MetaJson = TEXT("{\"color\":\"white\"}");
		return Fixture;
	}
}

/** Le schema est versionne : migrations appliquees, WAL actif, migration rejouable. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataSchemaTest,
	"Sceno.Data.Schema.Versioning",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataSchemaTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeTestDirectory(TEXT("schema"));
	const FString Path = Directory / TEXT("schema.db");

	FScenoDatabase Database;
	FString Error;
	TestTrue(TEXT("base ouverte"), Database.Open(Path, Error));
	TestEqual(TEXT("version du schema = version logiciel"), Database.GetSchemaVersion(), FScenoDatabase::GetSoftwareSchemaVersion());
	// WAL est demande a l'ouverture ; le SQLiteCore precompile du moteur (couche OS maison, sans
	// memoire partagee) le refuse et le repli documente est TRUNCATE.
	const FString JournalMode = Database.GetPragmaValue(TEXT("journal_mode")).ToLower();
	AddInfo(FString::Printf(TEXT("journal_mode effectif : %s"), *JournalMode));
	TestTrue(TEXT("journal WAL ou repli TRUNCATE"), JournalMode == TEXT("wal") || JournalMode == TEXT("truncate"));
	TestEqual(TEXT("foreign_keys"), Database.GetPragmaValue(TEXT("foreign_keys")), FString(TEXT("1")));

	// Les tables sont utilisables : un compte sur une table vide repond 0.
	FScenoFixtureRepo Fixtures(Database);
	TestEqual(TEXT("aucune fixture"), Fixtures.CountByProject(TEXT("inconnu")), 0);
	TestEqual(TEXT("aucun type"), Fixtures.CountTypes(), 0);

	FString MigrateError;
	TestTrue(TEXT("migration rejouable"), Database.Migrate(MigrateError));
	TestEqual(TEXT("version inchangee"), Database.GetSchemaVersion(), FScenoDatabase::GetSoftwareSchemaVersion());

	FString IntegrityError;
	TestTrue(TEXT("integrity_check ok"), Database.RunIntegrityCheck(IntegrityError));

	Database.Close();
	CleanupTestDirectory(Directory);
	return true;
}

/** CRUD complet des quatre repositories, avec champs binaires et cascade de suppression. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataRepoCrudTest,
	"Sceno.Data.Repo.Crud",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataRepoCrudTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeTestDirectory(TEXT("crud"));
	const FString Path = Directory / TEXT("crud.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		CleanupTestDirectory(Directory);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Soiree A");
	TestTrue(TEXT("projet cree"), Projects.Create(Project));
	TestFalse(TEXT("identifiant genere"), Project.Id.IsEmpty());
	TestTrue(TEXT("horodatage creation"), Project.CreatedAt > 0);
	TestEqual(TEXT("version de schema du projet"), Project.SchemaVersion, FScenoDatabase::GetSoftwareSchemaVersion());

	FScenoProject Loaded;
	TestTrue(TEXT("projet relu"), Projects.GetById(Project.Id, Loaded));
	TestEqual(TEXT("nom du projet"), Loaded.Name, FString(TEXT("Soiree A")));

	Loaded.Name = TEXT("Soiree A bis");
	TestTrue(TEXT("projet mis a jour"), Projects.Update(Loaded));
	TestTrue(TEXT("nom mis a jour"), Projects.GetById(Project.Id, Loaded));
	TestEqual(TEXT("nouveau nom"), Loaded.Name, FString(TEXT("Soiree A bis")));

	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	Layer.ProjectId = Project.Id;
	Layer.Name = TEXT("Parc");
	Layer.SortOrder = 3;
	TestTrue(TEXT("calque cree"), Layers.Create(Layer));
	TestTrue(TEXT("calque relu"), Layers.GetById(Layer.Id, Layer));
	TestTrue(TEXT("visible par defaut"), Layer.bVisible);
	TestEqual(TEXT("un calque dans le projet"), Layers.ListByProject(Project.Id).Num(), 1);

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.spot");
	Type.Name = TEXT("Spot 200");
	Type.Manufacturer = TEXT("Sceno");
	Type.Footprint = 12;
	Type.ModesJson = TEXT("[{\"name\":\"Basic\",\"footprint\":12}]");
	Type.GdtfBlob.Init(0x5A, 64);
	Type.Category = TEXT("Moving head");
	Type.WidthCm = 45.5;
	Type.HeightCm = 62.0;
	Type.DepthCm = 38.5;
	Type.WeightKg = 24.75;
	Type.PowerWatts = 575.0;
	Type.Connectors = TEXT("PowerCON TRUE1, XLR5");
	TestTrue(TEXT("type ecrit"), Fixtures.UpsertType(Type));

	FScenoFixtureTypeRow LoadedType;
	TestTrue(TEXT("type relu"), Fixtures.GetType(Type.Id, LoadedType));
	TestEqual(TEXT("empreinte du type"), LoadedType.Footprint, 12);
	TestEqual(TEXT("blob GDTF conserve"), LoadedType.GdtfBlob.Num(), 64);
	TestEqual(TEXT("categorie conservee"), LoadedType.Category, FString(TEXT("Moving head")));
	TestTrue(TEXT("largeur conservee"), FMath::IsNearlyEqual(LoadedType.WidthCm, 45.5, 1.e-4));
	TestTrue(TEXT("hauteur conservee"), FMath::IsNearlyEqual(LoadedType.HeightCm, 62.0, 1.e-4));
	TestTrue(TEXT("profondeur conservee"), FMath::IsNearlyEqual(LoadedType.DepthCm, 38.5, 1.e-4));
	TestTrue(TEXT("poids conserve"), FMath::IsNearlyEqual(LoadedType.WeightKg, 24.75, 1.e-4));
	TestTrue(TEXT("puissance conservee"), FMath::IsNearlyEqual(LoadedType.PowerWatts, 575.0, 1.e-4));
	TestEqual(TEXT("connecteurs conserves"), LoadedType.Connectors,
		FString(TEXT("PowerCON TRUE1, XLR5")));

	FScenoFixture Fixture = MakeTestFixture(Project.Id, Layer.Id, 0);
	Fixture.TypeId = Type.Id;
	TestTrue(TEXT("fixture ecrite"), Fixtures.Insert(Fixture));
	TestFalse(TEXT("fixture avec identifiant"), Fixture.Id.IsEmpty());

	FScenoFixture LoadedFixture;
	TestTrue(TEXT("fixture relue"), Fixtures.GetById(Fixture.Id, LoadedFixture));
	TestTrue(TEXT("position conservee"), LoadedFixture.Location.Equals(FVector(0.0, 250.0, 400.0), 0.001));
	TestTrue(TEXT("rotation conservee"), FMath::IsNearlyEqual(LoadedFixture.Rotation.Yaw, 0.0, 0.001));
	TestEqual(TEXT("meta_json conserve"), LoadedFixture.MetaJson, FString(TEXT("{\"color\":\"white\"}")));
	TestEqual(TEXT("canal adresse"), Fixtures.CountAtAddress(1, 1), 1);

	LoadedFixture.Address = 42;
	TestTrue(TEXT("fixture mise a jour"), Fixtures.Update(LoadedFixture));
	TestEqual(TEXT("ancienne adresse vide"), Fixtures.CountAtAddress(1, 1), 0);
	TestEqual(TEXT("nouvelle adresse"), Fixtures.CountAtAddress(1, 42), 1);
	TArray<FScenoFixture> LayerFixtures;
	TestEqual(TEXT("listing par calque"), Fixtures.ListByLayer(Layer.Id, LayerFixtures), 1);

	FScenoCableRepo Cables(Database);
	FScenoCable Cable;
	Cable.ProjectId = Project.Id;
	Cable.FromFixture = Fixture.Id;
	Cable.ToFixture = TEXT("fixture.absente");
	Cable.Connector = TEXT("XLR5");
	Cable.LengthM = 7.25;
	TestTrue(TEXT("cable cree"), Cables.Create(Cable));

	FScenoCable LoadedCable;
	TestTrue(TEXT("cable relu"), Cables.GetById(Cable.Id, LoadedCable));
	TestTrue(TEXT("longueur du cable"), FMath::IsNearlyEqual(LoadedCable.LengthM, 7.25, 0.001));
	TArray<FScenoCable> CableList;
	TestEqual(TEXT("un cable"), Cables.ListByProject(Project.Id, CableList), 1);

	FScenoInventoryRepo Inventory(Database);
	FScenoInventoryItem Item;
	Item.ProjectId = Project.Id;
	Item.TypeId = Type.Id;
	Item.Quantity = 12;
	Item.Owner = TEXT("Sceno");
	Item.DailyRate = 20.0;
	TestTrue(TEXT("inventaire cree"), Inventory.Create(Item));

	FScenoInventoryItem LoadedItem;
	TestTrue(TEXT("inventaire relu"), Inventory.GetById(Item.Id, LoadedItem));
	TestEqual(TEXT("quantite"), LoadedItem.Quantity, 12);
	TestEqual(TEXT("etat par defaut (migration 002)"), LoadedItem.Condition, FString(TEXT("good")));

	LoadedItem.Condition = TEXT("worn");
	TestTrue(TEXT("inventaire mis a jour"), Inventory.Update(LoadedItem));
	TestTrue(TEXT("etat mis a jour"), Inventory.GetById(Item.Id, LoadedItem));
	TestEqual(TEXT("nouvel etat"), LoadedItem.Condition, FString(TEXT("worn")));

	// Suppression du projet : les enfants partent avec lui.
	TestTrue(TEXT("projet supprime"), Projects.Delete(Project.Id));
	TestEqual(TEXT("fixtures supprimees"), Fixtures.CountByProject(Project.Id), 0);
	TestEqual(TEXT("calques supprimes"), Layers.ListByProject(Project.Id).Num(), 0);
	TArray<FScenoCable> CablesAfterDelete;
	TestEqual(TEXT("cables supprimes"), Cables.ListByProject(Project.Id, CablesAfterDelete), 0);
	TestFalse(TEXT("projet absent"), Projects.Exists(Project.Id));

	Database.Close();
	CleanupTestDirectory(Directory);
	return true;
}

/** Transaction : rollback sans donnee partielle, commit persistant, import tout ou rien. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataRollbackTest,
	"Sceno.Data.Transaction.Rollback",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataRollbackTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeTestDirectory(TEXT("rollback"));
	const FString Path = Directory / TEXT("rollback.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		CleanupTestDirectory(Directory);
		return false;
	}

	FScenoProjectRepo Projects(Database);

	// Rollback : rien n'est ecrit.
	{
		FScenoTransaction Transaction(Database);
		TestTrue(TEXT("transaction ouverte"), Transaction.IsActive());
		FScenoProject RolledBack;
		RolledBack.Name = TEXT("Annule");
		TestTrue(TEXT("insertion dans la transaction"), Projects.Create(RolledBack));
		TestTrue(TEXT("visible dans la transaction"), Projects.Exists(RolledBack.Id));
		Transaction.Rollback();

		TestFalse(TEXT("absent apres rollback"), Projects.Exists(RolledBack.Id));
	}

	// Commit : l'ecriture survit.
	FString CommittedId;
	{
		FScenoTransaction Transaction(Database);
		FScenoProject Committed;
		Committed.Name = TEXT("Valide");
		TestTrue(TEXT("insertion validee"), Projects.Create(Committed));
		CommittedId = Committed.Id;
		TestTrue(TEXT("commit"), Transaction.Commit());
	}
	TestTrue(TEXT("present apres commit"), Projects.Exists(CommittedId));

	// Import en double : la contrainte d'unicite annule tout le lot.
	FScenoProject Project;
	FScenoLayer Layer;
	CreateTestBase(Database, Project, Layer);

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Batch;
	for (int32 Index = 0; Index < 5; ++Index)
	{
		FScenoFixture Fixture = MakeTestFixture(Project.Id, Layer.Id, Index);
		Fixture.Id = FString::Printf(TEXT("lot.%d"), Index);
		Batch.Add(Fixture);
	}
	// Identifiant en double : la contrainte doit annuler tout le lot.
	Batch[4].Id = Batch[0].Id;

	int32 Inserted = 0;
	TestFalse(TEXT("lot refuse"), Fixtures.InsertBatch(Batch, Inserted));
	TestEqual(TEXT("aucune fixture ecrite"), Fixtures.CountByProject(Project.Id), 0);

	Database.Close();
	CleanupTestDirectory(Directory);
	return true;
}

/** Migration v1 -> v2 : donnees conservees et colonne ajoutee. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataMigrationTest,
	"Sceno.Data.Migrate.PreservesData",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataMigrationTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeTestDirectory(TEXT("migrate"));
	const FString Path = Directory / TEXT("v1.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base v1 ouverte"), Database.OpenAtVersion(Path, 1, Error)))
	{
		CleanupTestDirectory(Directory);
		return false;
	}
	TestEqual(TEXT("version 1"), Database.GetSchemaVersion(), 1);

	FScenoProject Project;
	FScenoLayer Layer;
	TestTrue(TEXT("projet et calque crees"), CreateTestBase(Database, Project, Layer));

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Batch;
	for (int32 Index = 0; Index < 25; ++Index)
	{
		FScenoFixture Fixture = MakeTestFixture(Project.Id, Layer.Id, Index);
		Fixture.Id = FString::Printf(TEXT("lot.%03d"), Index);
		Batch.Add(Fixture);
	}

	// Une base v1 a ete ecrite par l'ancien code : ses positions sont en centimetres.
	// On l'ecrit donc en SQL brut, sans passer par le repo actuel qui ecrit des metres
	// (sinon la migration 005 diviserait une seconde fois par 100).
	for (const FScenoFixture& Fixture : Batch)
	{
		const FString Sql = FString::Printf(
			TEXT("INSERT INTO fixture (id, project_id, layer_id, type_id, dmx_mode, universe, ")
			TEXT("address, pos_x, pos_y, pos_z, rot_pitch, rot_yaw, rot_roll, meta_json) ")
			TEXT("VALUES ('%s', '%s', '%s', '%s', '%s', %d, %d, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, '%s');"),
			*Fixture.Id, *Project.Id, *Layer.Id, *Fixture.TypeId, *Fixture.DmxMode,
			Fixture.Universe, Fixture.Address, Fixture.Location.X, Fixture.Location.Y,
			Fixture.Location.Z, Fixture.Rotation.Pitch, Fixture.Rotation.Yaw,
			Fixture.Rotation.Roll, *Fixture.MetaJson);
		TestTrue(FString::Printf(TEXT("fixture %s ecrite en v1"), *Fixture.Id),
			Database.GetHandle().Execute(*Sql));
	}

	FString MigrateError;
	TestTrue(TEXT("migration vers v2"), Database.Migrate(MigrateError));
	TestEqual(TEXT("version 2"), Database.GetSchemaVersion(), FScenoDatabase::GetSoftwareSchemaVersion());
	TestEqual(TEXT("fixtures conservees"), Fixtures.CountByProject(Project.Id), 25);

	FScenoFixture ReRead;
	TestTrue(TEXT("fixture relue apres migration"), Fixtures.GetById(Batch[7].Id, ReRead));
	TestTrue(TEXT("position conservee"), ReRead.Location.Equals(Batch[7].Location, 0.001));

	// La ligne de type ecrite en v1 traverse la migration 011 avec des valeurs sures.
	FScenoFixtureTypeRow MigratedType;
	if (TestTrue(TEXT("type v1 relu apres migration"), Fixtures.GetType(TEXT("type.test"), MigratedType)))
	{
		TestTrue(TEXT("categorie vide par defaut"), MigratedType.Category.IsEmpty());
		TestTrue(TEXT("largeur nulle par defaut"), FMath::IsNearlyZero(MigratedType.WidthCm));
		TestTrue(TEXT("poids nul par defaut"), FMath::IsNearlyZero(MigratedType.WeightKg));
		TestTrue(TEXT("puissance nulle par defaut"), FMath::IsNearlyZero(MigratedType.PowerWatts));
		TestTrue(TEXT("connecteurs vides par defaut"), MigratedType.Connectors.IsEmpty());

		MigratedType.Category = TEXT("PAR");
		MigratedType.WidthCm = 30.0;
		MigratedType.WeightKg = 7.5;
		MigratedType.PowerWatts = 180.0;
		MigratedType.Connectors = TEXT("Schuko, XLR3");
		TestTrue(TEXT("fiche migree modifiable"), Fixtures.UpsertType(MigratedType));
		FScenoFixtureTypeRow UpdatedType;
		TestTrue(TEXT("fiche migree relue"), Fixtures.GetType(TEXT("type.test"), UpdatedType));
		TestEqual(TEXT("categorie migree"), UpdatedType.Category, FString(TEXT("PAR")));
		TestTrue(TEXT("puissance migree"), FMath::IsNearlyEqual(UpdatedType.PowerWatts, 180.0, 1.e-4));
	}

	FScenoInventoryRepo Inventory(Database);
	FScenoInventoryItem Item;
	Item.ProjectId = Project.Id;
	Item.Quantity = 3;
	TestTrue(TEXT("colonne condition disponible"), Inventory.Create(Item));

	Database.Close();
	CleanupTestDirectory(Directory);
	return true;
}

/** Import de 50 fixtures : une transaction, sous 100 ms, tout ou rien. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataImportTest,
	"Sceno.Data.Batch.Import50",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataImportTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeTestDirectory(TEXT("import"));
	const FString Path = Directory / TEXT("import.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		CleanupTestDirectory(Directory);
		return false;
	}

	FScenoProject Project;
	FScenoLayer Layer;
	CreateTestBase(Database, Project, Layer);

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Batch;
	for (int32 Index = 0; Index < 50; ++Index)
	{
		Batch.Add(MakeTestFixture(Project.Id, Layer.Id, Index));
	}

	int32 Inserted = 0;
	const double Start = FPlatformTime::Seconds();
	const bool bOk = Fixtures.InsertBatch(Batch, Inserted);
	const double ElapsedMs = (FPlatformTime::Seconds() - Start) * 1000.0;

	TestTrue(TEXT("import reussi"), bOk);
	TestEqual(TEXT("50 fixtures ecrites"), Inserted, 50);
	TestEqual(TEXT("50 fixtures en base"), Fixtures.CountByProject(Project.Id), 50);
	TestTrue(TEXT("import sous 100 ms"), ElapsedMs < 100.0);
	AddInfo(FString::Printf(TEXT("Import de 50 fixtures : %.2f ms"), ElapsedMs));

	// Ecriture + relecture sous 50 ms sur une fixture de cette base.
	FScenoFixture Fixture = Batch[0];
	Fixture.Address = 300;
	const double LatencyStart = FPlatformTime::Seconds();
	Fixtures.Update(Fixture);
	FScenoFixture ReadBack;
	const bool bReadBack = Fixtures.GetById(Fixture.Id, ReadBack);
	const double LatencyMs = (FPlatformTime::Seconds() - LatencyStart) * 1000.0;

	TestTrue(TEXT("relecture apres ecriture"), bReadBack);
	TestEqual(TEXT("adresse relue"), ReadBack.Address, 300);
	TestTrue(TEXT("ecriture + relecture sous 50 ms"), LatencyMs < 50.0);

	Database.Close();
	CleanupTestDirectory(Directory);
	return true;
}

/** Archive .sceno : sauvegarde, listing des entrees, restauration verifiee. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataProjectFileTest,
	"Sceno.Data.ProjectFile.RoundTrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataProjectFileTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeTestDirectory(TEXT("archive"));
	const FString Path = Directory / TEXT("source.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		CleanupTestDirectory(Directory);
		return false;
	}

	FScenoProject Project;
	FScenoLayer Layer;
	CreateTestBase(Database, Project, Layer);

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Batch;
	for (int32 Index = 0; Index < 100; ++Index)
	{
		Batch.Add(MakeTestFixture(Project.Id, Layer.Id, Index));
	}
	int32 Inserted = 0;
	TestTrue(TEXT("fixtures ecrites"), Fixtures.InsertBatch(Batch, Inserted));

	FScenoCableRepo Cables(Database);
	FScenoCable Cable;
	Cable.ProjectId = Project.Id;
	Cable.FromFixture = Batch[0].Id;
	Cable.ToFixture = Batch[1].Id;
	Cable.LengthM = 3.5;
	TestTrue(TEXT("cable ecrit"), Cables.Create(Cable));

	const FString AssetPath = Directory / TEXT("fixture.gdtf");
	TArray<uint8> AssetBytes;
	AssetBytes.Init(0x33, 1024);
	FFileHelper::SaveArrayToFile(AssetBytes, *AssetPath);

	const FString ArchivePath = Directory / TEXT("projet.sceno");
	FString SaveError;
	TestTrue(TEXT("archive ecrite"), FScenoProjectFile::Save(ArchivePath, Database, { AssetPath }, SaveError));

	TArray<FString> Names;
	FString ListError;
	TestTrue(TEXT("archive listee"), FScenoProjectFile::ListFiles(ArchivePath, Names, ListError));
	TestEqual(TEXT("deux entrees"), Names.Num(), 2);
	TestTrue(TEXT("base dans l'archive"), Names.ContainsByPredicate(
		[](const FString& Name) { return Name == TEXT("project.db"); }));

	Database.Close();

	const FString RestoredPath = Directory / TEXT("restored.db");
	const FString RestoredAssets = Directory / TEXT("assets");
	FString LoadError;
	TestTrue(TEXT("archive restauree"), FScenoProjectFile::Load(ArchivePath, RestoredPath, RestoredAssets, LoadError));

	FScenoDatabase Restored;
	FString RestoredError;
	TestTrue(TEXT("base restauree ouverte"), Restored.Open(RestoredPath, RestoredError));

	FScenoFixtureRepo RestoredFixtures(Restored);
	TestEqual(TEXT("fixtures restaurees"), RestoredFixtures.CountByProject(Project.Id), 100);

	FScenoCableRepo RestoredCables(Restored);
	TArray<FScenoCable> RestoredList;
	TestEqual(TEXT("cable restaure"), RestoredCables.ListByProject(Project.Id, RestoredList), 1);

	FString IntegrityError;
	TestTrue(TEXT("integrite de la base restauree"), Restored.RunIntegrityCheck(IntegrityError));
	TestTrue(TEXT("asset restaure"), FPaths::FileExists(RestoredAssets / TEXT("fixture.gdtf")));

	Restored.Close();
	CleanupTestDirectory(Directory);
	return true;
}

/** Corruption : la base corrompue est refusee, l'archive alteree aussi. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataCorruptionTest,
	"Sceno.Data.Corrupt.Rejected",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataCorruptionTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeTestDirectory(TEXT("corrupt"));
	const FString Path = Directory / TEXT("source.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		CleanupTestDirectory(Directory);
		return false;
	}

	FScenoProject Project;
	FScenoLayer Layer;
	CreateTestBase(Database, Project, Layer);

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Batch;
	for (int32 Index = 0; Index < 200; ++Index)
	{
		Batch.Add(MakeTestFixture(Project.Id, Layer.Id, Index));
	}
	int32 Inserted = 0;
	Fixtures.InsertBatch(Batch, Inserted);
	Database.Checkpoint(Error);
	Database.Close();

	// Base corrompue : pages de donnees ecrasees.
	const FString CorruptPath = Directory / TEXT("corrupt.db");
	IFileManager::Get().Copy(*CorruptPath, *Path, true, true);

	TArray<uint8> Bytes;
	TestTrue(TEXT("base copiee"), FFileHelper::LoadFileToArray(Bytes, *CorruptPath));
	// En-tete b-tree de la page 1 (schema sqlite_master).
	const int32 Offset = 100;
	for (int32 Index = 0; Index < 64 && Offset + Index < Bytes.Num(); ++Index)
	{
		Bytes[Offset + Index] = 0xFF;
	}
	TestTrue(TEXT("copie corrompue"), FFileHelper::SaveArrayToFile(Bytes, *CorruptPath));

	FScenoDatabase Corrupted;
	FString CorruptError;
	TestFalse(TEXT("ouverture refusee"), Corrupted.Open(CorruptPath, CorruptError));
	TestFalse(TEXT("message d'erreur present"), CorruptError.IsEmpty());
	Corrupted.Close();

	// Archive alteree : le CRC doit la refuser.
	const FString ArchivePath = Directory / TEXT("corrupt.sceno");
	FScenoDatabase Source;
	if (Source.Open(Path, Error))
	{
		FString SaveError;
		FScenoProjectFile::Save(ArchivePath, Source, {}, SaveError);
		Source.Close();
	}

	TArray<uint8> ArchiveBytes;
	TestTrue(TEXT("archive lue"), FFileHelper::LoadFileToArray(ArchiveBytes, *ArchivePath));
	if (ArchiveBytes.Num() > 512)
	{
		ArchiveBytes[300] ^= 0xFF;
	}
	TestTrue(TEXT("archive alteree"), FFileHelper::SaveArrayToFile(ArchiveBytes, *ArchivePath));

	FString LoadError;
	TestFalse(TEXT("archive refusee"), FScenoProjectFile::Load(ArchivePath,
		Directory / TEXT("restored.db"), Directory / TEXT("assets"), LoadError));

	CleanupTestDirectory(Directory);
	return true;
}

/** Table d'etat (migration 004) : blob conserve octet pour octet, remplacement, liste, suppression. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataStateRepoTest,
	"Sceno.Data.State.RoundTrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataStateRepoTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeTestDirectory(TEXT("state"));
	FScenoDatabase Database;
	FString Error;
	TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("state.db"), Error));

	FScenoProject Project;
	FScenoLayer Layer;
	TestTrue(TEXT("base de test"), CreateTestBase(Database, Project, Layer));

	TArray<uint8> Payload;
	Payload.SetNumUninitialized(64);
	for (int32 Index = 0; Index < Payload.Num(); ++Index)
	{
		Payload[Index] = static_cast<uint8>(Index * 7);
	}

	FScenoStateRepo Repo(Database);
	TestTrue(TEXT("ecriture"), Repo.Save(TEXT("state.test:1"), Project.Id, TEXT("test.profile"),
		TEXT("{\"version\":1}"), Payload));

	FScenoStateRecord Record;
	TestTrue(TEXT("lecture"), Repo.Load(TEXT("state.test:1"), Record));
	TestEqual(TEXT("type conserve"), Record.Kind, FString(TEXT("test.profile")));
	TestTrue(TEXT("blob identique octet pour octet"), Record.Data == Payload);

	TArray<uint8> Replacement;
	Replacement.Add(42);
	TestTrue(TEXT("remplacement meme id"), Repo.Save(TEXT("state.test:1"), Project.Id,
		TEXT("test.profile"), TEXT("{\"version\":2}"), Replacement));
	TestTrue(TEXT("relecture"), Repo.Load(TEXT("state.test:1"), Record));
	TestEqual(TEXT("nouvelle taille"), Record.Data.Num(), 1);
	TestTrue(TEXT("metadonnees remplacees"), Record.MetaJson.Contains(TEXT("\"version\":2")));

	TestTrue(TEXT("second enregistrement"), Repo.Save(TEXT("state.test:2"), Project.Id,
		TEXT("test.profile"), TEXT("{}"), TArray<uint8>()));
	TArray<FScenoStateRecord> Records;
	TestEqual(TEXT("deux enregistrements du type"), Repo.ListByKind(Project.Id, TEXT("test.profile"), Records), 2);
	Records.Reset();
	TestEqual(TEXT("autre type vide"), Repo.ListByKind(Project.Id, TEXT("autre.type"), Records), 0);

	TestTrue(TEXT("suppression"), Repo.Delete(TEXT("state.test:1")));
	TestFalse(TEXT("absent apres suppression"), Repo.Load(TEXT("state.test:1"), Record));

	Database.Close();
	CleanupTestDirectory(Directory);
	return true;
}

/** Cache des fixtures : chargement initial puis entretien par les change sets, sans SQL. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataFixtureCacheTest,
	"Sceno.Data.FixtureCache.ChangeSets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataFixtureCacheTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeTestDirectory(TEXT("cache"));
	FScenoDatabase Database;
	FString Error;
	TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("cache.db"), Error));

	FScenoProject Project;
	FScenoLayer Layer;
	TestTrue(TEXT("base de test"), CreateTestBase(Database, Project, Layer));

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture First = MakeTestFixture(Project.Id, Layer.Id, 0);
	FScenoFixture Second = MakeTestFixture(Project.Id, Layer.Id, 1);
	TestTrue(TEXT("fixture 1"), Fixtures.Insert(First));
	TestTrue(TEXT("fixture 2"), Fixtures.Insert(Second));

	FScenoFixtureCache Cache(Database);
	TestEqual(TEXT("chargement initial"), Cache.Reload(Project.Id), 2);
	TestNotNull(TEXT("fixture 1 en cache"), Cache.Find(First.Id));

	FScenoChangeSet Move = FScenoChangeSet::Make(EScenoChangeOrigin::Viewport3D, EScenoEntityKind::Fixture, 2);
	Move.AddEntity(First.Id, TArray<FScenoFieldChange>{ FScenoFieldChange(TEXT("pos_x"), TEXT("0"), TEXT("1234")) });
	Cache.ApplyChangeSet(Move);
	TestNotNull(TEXT("fixture 1 toujours presente"), Cache.Find(First.Id));
	TestEqual(TEXT("position appliquee"), Cache.Find(First.Id)->Location.X, 1234.0);

	FScenoChangeSet Remove = FScenoChangeSet::Make(EScenoChangeOrigin::System, EScenoEntityKind::Fixture, 3);
	Remove.AddEntity(Second.Id, TArray<FScenoFieldChange>{});
	Remove.Entities.Last().Operation = EScenoEditOperation::Delete;
	Cache.ApplyChangeSet(Remove);
	TestEqual(TEXT("suppression appliquee"), Cache.Num(), 1);
	TestNull(TEXT("fixture 2 retiree"), Cache.Find(Second.Id));

	TMap<FName, FString> Created;
	Created.Add(TEXT("project_id"), Project.Id);
	Created.Add(TEXT("layer_id"), Layer.Id);
	Created.Add(TEXT("type_id"), TEXT("type.test"));
	Created.Add(TEXT("universe"), TEXT("3"));
	Created.Add(TEXT("address"), TEXT("17"));
	Created.Add(TEXT("pos_x"), TEXT("10"));
	Created.Add(TEXT("pos_y"), TEXT("20"));
	Created.Add(TEXT("pos_z"), TEXT("30"));
	FScenoChangeSet Add = FScenoChangeSet::Make(EScenoChangeOrigin::Import, EScenoEntityKind::Fixture, 4);
	Add.AddCreatedEntity(TEXT("fixture.importee"), TArray<FScenoFieldChange>{}, MoveTemp(Created));
	Cache.ApplyChangeSet(Add);
	TestEqual(TEXT("creation appliquee"), Cache.Num(), 2);
	TestNotNull(TEXT("fixture importee en cache"), Cache.Find(TEXT("fixture.importee")));
	TestEqual(TEXT("adresse importee"), Cache.Find(TEXT("fixture.importee"))->Address, 17);

	Database.Close();
	CleanupTestDirectory(Directory);
	return true;
}

/** Undo d'un import : le change set inverse supprime les lignes, le redo les reinsere. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoDataImportUndoTest,
	"Sceno.Data.ChangeSet.UndoImport",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoDataImportUndoTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeTestDirectory(TEXT("undo"));
	FScenoDatabase Database;
	FString Error;
	TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("undo.db"), Error));

	FScenoProject Project;
	FScenoLayer Layer;
	TestTrue(TEXT("base de test"), CreateTestBase(Database, Project, Layer));

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Imported;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FScenoFixture Fixture = MakeTestFixture(Project.Id, Layer.Id, Index);
		TestTrue(TEXT("fixture importee"), Fixtures.Insert(Fixture));
		Imported.Add(Fixture);
	}

	FScenoChangeSet ImportSet = FScenoChangeSet::Make(EScenoChangeOrigin::Import, EScenoEntityKind::Fixture, 1);
	for (const FScenoFixture& Fixture : Imported)
	{
		TMap<FName, FString> Values;
		Values.Add(TEXT("project_id"), Fixture.ProjectId);
		Values.Add(TEXT("layer_id"), Fixture.LayerId);
		Values.Add(TEXT("type_id"), Fixture.TypeId);
		Values.Add(TEXT("dmx_mode"), Fixture.DmxMode);
		Values.Add(TEXT("universe"), FString::FromInt(Fixture.Universe));
		Values.Add(TEXT("address"), FString::FromInt(Fixture.Address));
		ImportSet.AddCreatedEntity(Fixture.Id, TArray<FScenoFieldChange>{}, MoveTemp(Values));
	}
	TestEqual(TEXT("change set d'import"), ImportSet.NumEntities(), 3);

	FString ApplyError;
	const FScenoChangeSet UndoSet = ImportSet.MakeInverse(EScenoChangeOrigin::UndoRedo);
	TestTrue(TEXT("undo applique"), ScenoChangeApplier::Apply(Database, UndoSet, false, ApplyError));
	TestEqual(TEXT("lignes supprimees par l'undo"), Fixtures.CountByProject(Project.Id), 0);

	const bool bRedo = ScenoChangeApplier::Apply(Database, ImportSet, false, ApplyError);
	AddInfo(FString::Printf(TEXT("erreur de redo : %s"), *ApplyError));
	TestTrue(TEXT("redo applique"), bRedo);
	TestEqual(TEXT("lignes restaurees par le redo"), Fixtures.CountByProject(Project.Id), 3);

	Database.Close();
	CleanupTestDirectory(Directory);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
