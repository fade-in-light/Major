// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "GDTF/ScenoTypeLibrary.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoFixtureRepo.h"

namespace
{
	FString MakeCatalogTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Catalog") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	void CleanupCatalogTestDirectory(const FString& Directory)
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	/** GDTF de test livres dans le depot (donnees ecrites pour ces tests, libres de droits). */
	FString CatalogGdtfDirectory()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectPluginsDir() / TEXT("ScenoCAD/TestData/GDTF"));
	}
}

// ---------------------------------------------------------------------------
// Sceno.Catalog.Import — un GDTF reel produit un type complet.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCatalogImportTest, "Sceno.Catalog.Import",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoCatalogImportTest::RunTest(const FString& Parameters)
{
	const FString File = CatalogGdtfDirectory() / TEXT("ScenoTest_MH1.gdtf");
	if (!TestTrue(TEXT("GDTF de test present"), IFileManager::Get().FileExists(*File)))
	{
		return false;
	}

	const FString Directory = MakeCatalogTestDirectory(TEXT("Import"));
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("catalog.db"), Error)))
	{
		CleanupCatalogTestDirectory(Directory);
		return false;
	}

	FScenoTypeLibrary Library(Database);
	const FScenoTypeImportSummary Summary = Library.ImportFile(File);

	TestEqual(TEXT("un type cree"), Summary.Created, 1);
	TestEqual(TEXT("aucune mise a jour"), Summary.Updated, 0);
	TestEqual(TEXT("aucun echec"), Summary.Failed, 0);
	TestEqual(TEXT("une entree de rapport"), Summary.Items.Num(), 1);
	TestEqual(TEXT("rapport lisible"), Summary.Describe(), FString(TEXT("1 crees, 0 mis a jour, 0 echec(s)")));
	TestEqual(TEXT("un type en base"), Library.Count(), 1);

	FScenoFixtureTypeRow Row;
	if (TestTrue(TEXT("type retrouve par identifiant"), Library.Find(TEXT("sceno-test.mh-1"), Row)))
	{
		TestEqual(TEXT("fabricant"), Row.Manufacturer, FString(TEXT("Sceno Test")));
		TestEqual(TEXT("modele"), Row.Name, FString(TEXT("MH-1")));
		TestEqual(TEXT("footprint du mode par defaut"), Row.Footprint, 16);
		TestTrue(TEXT("les deux modes sont serialises"), Row.ModesJson.Contains(TEXT("Extended")));
		TestTrue(TEXT("footprint du second mode present"), Row.ModesJson.Contains(TEXT("24")));
		TestTrue(TEXT("blob GDTF stocke"), Row.GdtfBlob.Num() > 0);
	}

	// Le parseur lit aussi les axes et la roue : verifions le modele source, pas seulement la ligne.
	const FScenoTypeImportItem& Item = Summary.Items[0];
	TestEqual(TEXT("identifiant stable"), Item.TypeId, FString(TEXT("sceno-test.mh-1")));
	TestTrue(TEXT("detail d'import chiffre"), Item.Detail.Contains(TEXT("modes=2")));

	Database.Close();
	CleanupCatalogTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Catalog.Dedupe — re-importer met a jour la meme ligne.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCatalogDedupeTest, "Sceno.Catalog.Dedupe",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoCatalogDedupeTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeCatalogTestDirectory(TEXT("Dedupe"));
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("catalog.db"), Error)))
	{
		CleanupCatalogTestDirectory(Directory);
		return false;
	}

	FScenoTypeLibrary Library(Database);
	const FString File = CatalogGdtfDirectory() / TEXT("ScenoTest_MH1.gdtf");

	const FScenoTypeImportSummary First = Library.ImportFile(File);
	const FScenoTypeImportSummary Second = Library.ImportFile(File);

	TestEqual(TEXT("premier import cree"), First.Created, 1);
	TestEqual(TEXT("second import met a jour"), Second.Updated, 1);
	TestEqual(TEXT("second import ne cree rien"), Second.Created, 0);
	TestEqual(TEXT("aucun doublon en base"), Library.Count(), 1);
	TestEqual(TEXT("identifiant inchange"), Second.Items[0].TypeId, First.Items[0].TypeId);

	// Identite metier : une ligne ecrite sans passer par l'import (autre identifiant, meme
	// fabricant+modele) est reprise au lieu d'etre dupliquee. Base neuve : sur la precedente,
	// l'identifiant derive existe deja et c'est lui qui serait mis a jour.
	const FString OtherDirectory = MakeCatalogTestDirectory(TEXT("DedupeManual"));
	FScenoDatabase OtherDatabase;
	if (TestTrue(TEXT("seconde base ouverte"), OtherDatabase.Open(OtherDirectory / TEXT("catalog.db"), Error)))
	{
		FScenoFixtureRepo Repo(OtherDatabase);
		FScenoFixtureTypeRow Manual;
		Manual.Id = TEXT("ligne.manuelle.mh1");
		Manual.Name = TEXT("MH-1");
		Manual.Manufacturer = TEXT("Sceno Test");
		Manual.Footprint = 4;
		Manual.Category = TEXT("Moving head");
		Manual.WidthCm = 42.0;
		Manual.HeightCm = 58.0;
		Manual.DepthCm = 35.0;
		Manual.WeightKg = 21.5;
		Manual.PowerWatts = 480.0;
		Manual.Connectors = TEXT("PowerCON, XLR5");
		TestTrue(TEXT("ligne manuelle ecrite"), Repo.UpsertType(Manual));

		FScenoTypeLibrary OtherLibrary(OtherDatabase);
		const FScenoTypeImportSummary Third = OtherLibrary.ImportFile(File);
		TestEqual(TEXT("ligne manuelle reprise"), Third.Updated, 1);
		TestEqual(TEXT("toujours une seule ligne"), OtherLibrary.Count(), 1);
		TestEqual(TEXT("identifiant de la ligne existante conserve"), Third.Items[0].TypeId,
			FString(TEXT("ligne.manuelle.mh1")));
		TestEqual(TEXT("footprint rafraichi par l'import"), [&OtherDatabase]()
		{
			FScenoFixtureTypeRow Row;
			FScenoTypeLibrary Read(OtherDatabase);
			Read.Find(TEXT("ligne.manuelle.mh1"), Row);
			return Row.Footprint;
		}(), 16);

		// Le GDTF ne porte pas la fiche technique : le re-import la conserve (T3).
		FScenoFixtureTypeRow AfterImport;
		if (TestTrue(TEXT("ligne reimportee relue"), Repo.GetType(TEXT("ligne.manuelle.mh1"), AfterImport)))
		{
			TestEqual(TEXT("categorie conservee au re-import"), AfterImport.Category,
				FString(TEXT("Moving head")));
			TestTrue(TEXT("largeur conservee au re-import"),
				FMath::IsNearlyEqual(AfterImport.WidthCm, 42.0, 1.e-4));
			TestTrue(TEXT("poids conserve au re-import"),
				FMath::IsNearlyEqual(AfterImport.WeightKg, 21.5, 1.e-4));
			TestTrue(TEXT("puissance conservee au re-import"),
				FMath::IsNearlyEqual(AfterImport.PowerWatts, 480.0, 1.e-4));
			TestEqual(TEXT("connecteurs conserves au re-import"), AfterImport.Connectors,
				FString(TEXT("PowerCON, XLR5")));
		}

		OtherDatabase.Close();
	}
	CleanupCatalogTestDirectory(OtherDirectory);

	Database.Close();
	CleanupCatalogTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Catalog.Failures — fichiers casses : message clair, aucun crash, pas d'ecriture.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCatalogFailuresTest, "Sceno.Catalog.Failures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoCatalogFailuresTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeCatalogTestDirectory(TEXT("Failures"));
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("catalog.db"), Error)))
	{
		CleanupCatalogTestDirectory(Directory);
		return false;
	}

	FScenoTypeLibrary Library(Database);
	const FString GdtfDirectory = CatalogGdtfDirectory();

	// Archive sans description.xml.
	const FScenoTypeImportSummary Broken = Library.ImportFile(GdtfDirectory / TEXT("Broken.gdtf"));
	TestEqual(TEXT("archive incomplete refusee"), Broken.Failed, 1);
	TestTrue(TEXT("raison donnee"), !Broken.Items[0].Detail.IsEmpty());
	TestTrue(TEXT("aucun type ecrit"), Library.Count() == 0);

	// Fichier binaire quelconque.
	const FScenoTypeImportSummary Garbage = Library.ImportFile(GdtfDirectory / TEXT("Garbage.gdtf"));
	TestEqual(TEXT("fichier binaire refuse"), Garbage.Failed, 1);
	TestTrue(TEXT("raison donnee pour le binaire"), !Garbage.Items[0].Detail.IsEmpty());

	// Fichier inexistant.
	const FScenoTypeImportSummary Missing = Library.ImportFile(GdtfDirectory / TEXT("Absent.gdtf"));
	TestEqual(TEXT("fichier absent signale"), Missing.Failed, 1);
	TestTrue(TEXT("base toujours vide"), Library.Count() == 0);

	// Dossier complet : les 3 valides passent, les 2 casses echouent, les autres sont ignores.
	const FScenoTypeImportSummary All = Library.ImportDirectory(GdtfDirectory);
	TestEqual(TEXT("trois types importes"), All.Created, 3);
	TestEqual(TEXT("deux echecs"), All.Failed, 2);
	TestEqual(TEXT("trois lignes en base"), Library.Count(), 3);
	TestTrue(TEXT("rapport de dossier lisible"), All.Describe().Contains(TEXT("3 crees")));

	Database.Close();
	CleanupCatalogTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Catalog.Listing — tri, recherche par identite, suppression.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCatalogListingTest, "Sceno.Catalog.Listing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoCatalogListingTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeCatalogTestDirectory(TEXT("Listing"));
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("catalog.db"), Error)))
	{
		CleanupCatalogTestDirectory(Directory);
		return false;
	}

	FScenoTypeLibrary Library(Database);
	Library.ImportFile(CatalogGdtfDirectory() / TEXT("ScenoTest_Wash1.gdtf"));
	Library.ImportFile(CatalogGdtfDirectory() / TEXT("ScenoTest_Multi.gdtf"));

	TArray<FScenoFixtureTypeRow> Types;
	TestEqual(TEXT("deux types listes"), Library.List(Types), 2);
	if (Types.Num() == 2)
	{
		// Tri par nom : MH ? non, ici "Multi-3" avant "Wash-1".
		TestEqual(TEXT("tri par nom"), Types[0].Name, FString(TEXT("Multi-3")));
		TestEqual(TEXT("footprint du premier mode de Multi-3"), Types[0].Footprint, 3);
		TestEqual(TEXT("second type"), Types[1].Name, FString(TEXT("Wash-1")));
		TestEqual(TEXT("footprint Wash-1"), Types[1].Footprint, 14);
	}

	FScenoFixtureTypeRow Found;
	TestTrue(TEXT("recherche par identite fabricant+modele"),
		Library.FindByManufacturerModel(TEXT("Sceno Test"), TEXT("Wash-1"), Found));
	TestEqual(TEXT("identifiant trouve"), Found.Id, FString(TEXT("sceno-test.wash-1")));

	TestTrue(TEXT("suppression"), Library.Remove(TEXT("sceno-test.wash-1")));
	TestEqual(TEXT("un type restant"), Library.Count(), 1);
	TestFalse(TEXT("type supprime introuvable"), Library.Find(TEXT("sceno-test.wash-1"), Found));

	TestEqual(TEXT("identifiant derive"), FScenoTypeLibrary::MakeTypeId(TEXT("Sceno Test"), TEXT("MH-1")),
		FString(TEXT("sceno-test.mh-1")));
	TestEqual(TEXT("identifiant sans fabricant"), FScenoTypeLibrary::MakeTypeId(TEXT(""), TEXT("Solo")),
		FString(TEXT("solo")));
	TestEqual(TEXT("identifiant vide"), FScenoTypeLibrary::MakeTypeId(TEXT("  "), TEXT("  ")),
		FString(TEXT("type-inconnu")));

	Database.Close();
	CleanupCatalogTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Catalog.Recursion — « a plat » ne lit que le dossier, recursif descend.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCatalogRecursionTest, "Sceno.Catalog.Recursion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoCatalogRecursionTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeCatalogTestDirectory(TEXT("Recursion"));
	const FString SubDirectory = Directory / TEXT("subset") / TEXT("nested");
	IFileManager::Get().MakeDirectory(*SubDirectory, true);

	const FString Source = CatalogGdtfDirectory() / TEXT("ScenoTest_Wash1.gdtf");
	TestTrue(TEXT("copie a la racine"), IFileManager::Get().Copy(*(Directory / TEXT("Top.gdtf")), *Source) == 0);
	TestTrue(TEXT("copie dans le sous-dossier"),
		IFileManager::Get().Copy(*(SubDirectory / TEXT("Deep.gdtf")), *Source) == 0);
	// Un fichier non GDTF ne doit jamais etre importe.
	FFileHelper::SaveStringToFile(TEXT("rien"), *(Directory / TEXT("notes.txt")));

	FScenoDatabase FlatDatabase;
	FString Error;
	if (!TestTrue(TEXT("base a plat ouverte"), FlatDatabase.Open(Directory / TEXT("flat.db"), Error)))
	{
		CleanupCatalogTestDirectory(Directory);
		return false;
	}
	FScenoTypeLibrary FlatLibrary(FlatDatabase);
	const FScenoTypeImportSummary Flat = FlatLibrary.ImportDirectory(Directory, false);
	TestEqual(TEXT("a plat : un seul fichier vu"), Flat.Items.Num(), 1);
	TestEqual(TEXT("a plat : un type"), FlatLibrary.Count(), 1);
	FlatDatabase.Close();

	FScenoDatabase DeepDatabase;
	if (!TestTrue(TEXT("base recursive ouverte"), DeepDatabase.Open(Directory / TEXT("deep.db"), Error)))
	{
		CleanupCatalogTestDirectory(Directory);
		return false;
	}
	FScenoTypeLibrary DeepLibrary(DeepDatabase);
	const FScenoTypeImportSummary Deep = DeepLibrary.ImportDirectory(Directory, true);
	TestEqual(TEXT("recursif : deux fichiers vus"), Deep.Items.Num(), 2);
	// Meme fabricant+modele : la premiere copie cree, la seconde met a jour la meme ligne.
	TestEqual(TEXT("recursif : une creation"), Deep.Created, 1);
	TestEqual(TEXT("recursif : une mise a jour"), Deep.Updated, 1);
	TestEqual(TEXT("recursif : une seule ligne en base"), DeepLibrary.Count(), 1);
	DeepDatabase.Close();

	CleanupCatalogTestDirectory(Directory);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
