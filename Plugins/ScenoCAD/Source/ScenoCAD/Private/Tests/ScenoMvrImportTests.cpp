// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "MVR/ScenoMvrImporter.h"
#include "Misc/Paths.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeMvrTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/MvrImport") /
			FString::Printf(TEXT("mvr-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	FString MvrTestDataPath(const TCHAR* FileName)
	{
		return FPaths::ConvertRelativePathToFull(
			FPaths::ProjectPluginsDir() / TEXT("ScenoCAD/TestData/MVR") / FileName);
	}

	bool CreateMvrProject(FScenoDatabase& Database, FString& OutProjectId)
	{
		FScenoProjectRepo Projects(Database);
		FScenoProject Project;
		Project.Name = TEXT("Projet MVR");
		if (!Projects.Create(Project))
		{
			return false;
		}
		OutProjectId = Project.Id;

		FScenoFixtureRepo Fixtures(Database);
		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.mvr.mh1");
		Type.Name = TEXT("Sceno Test MH1");
		Type.Manufacturer = TEXT("Sceno");
		Type.Footprint = 16;
		return Fixtures.UpsertType(Type);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Catalog.MvrImport — scene MVR : resolution des types, calques,
// positions en centimetres, types inconnus listes, re-import sans doublon,
// import annulable d'un seul geste.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMvrImportTest, "Sceno.Catalog.MvrImport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoMvrImportTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeMvrTestDirectory();
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("mvr.db"), Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FString ProjectId;
	if (!TestTrue(TEXT("projet cree"), CreateMvrProject(Database, ProjectId)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoChangeBus Bus;
	FScenoUndoStack Undo(Database, Bus);
	FScenoMvrImporter Importer(Database, Bus);
	Importer.SetUndoStack(&Undo);

	FScenoMvrImportOptions Options;
	Options.ProjectId = ProjectId;

	FScenoFixtureRepo Fixtures(Database);
	FScenoLayerRepo Layers(Database);

	// --- premier fichier : 2 fixtures, 1 type inconnu ----------------------
	const FScenoMvrImportResult Small = Importer.ImportFile(MvrTestDataPath(TEXT("Small.mvr")), Options);
	if (!TestTrue(TEXT("import Small.mvr reussi"), Small.bSucceeded))
	{
		AddError(Small.Error);
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	TestEqual(TEXT("2 fixtures lues"), Small.FixturesFound, 2);
	TestEqual(TEXT("2 fixtures ecrites"), Small.Imported, 2);
	TestEqual(TEXT("1 type inconnu"), Small.UnknownTypes, 1);
	TestTrue(TEXT("spec inconnue listee"), Small.UnknownTypeSpecs.Contains(FString(TEXT("Inconnu.gdtf"))));
	TestTrue(TEXT("calque cree"), Small.CreatedLayers.Contains(FString(TEXT("Scene"))));

	TArray<FScenoFixture> Stored;
	TestEqual(TEXT("2 fixtures en base"), Fixtures.ListByProject(ProjectId, Stored), 2);

	const FScenoFixture* Known = Stored.FindByPredicate([](const FScenoFixture& Fixture)
	{
		return Fixture.DmxMode == TEXT("Basic") && Fixture.Address == 1;
	});
	if (TestNotNull(TEXT("fixture patchee trouvee"), Known))
	{
		TestEqual(TEXT("univers"), Known->Universe, 1);
		TestEqual(TEXT("type resolu"), Known->TypeId, FString(TEXT("type.mvr.mh1")));
		// 1000 mm = 100 cm
		TestEqual(TEXT("X en cm"), static_cast<int32>(Known->Location.X), 100);
		TestEqual(TEXT("Y en cm"), static_cast<int32>(Known->Location.Y), 200);
		TestEqual(TEXT("Z en cm"), static_cast<int32>(Known->Location.Z), 300);
	}

	const FScenoFixture* Unknown = Stored.FindByPredicate([](const FScenoFixture& Fixture)
	{
		return Fixture.TypeId == TEXT("type.inconnu");
	});
	if (TestNotNull(TEXT("fixture sur type de remplacement"), Unknown))
	{
		TestEqual(TEXT("adresse conservee"), Unknown->Address, 20);
	}

	// --- une seule entree d'undo -------------------------------------------
	TestEqual(TEXT("import = une entree d'undo"), Undo.NumUndo(), 1);

	if (TestTrue(TEXT("undo de l'import"), Undo.Undo(Error)))
	{
		TArray<FScenoFixture> AfterUndo;
		TestEqual(TEXT("fixtures retirees"), Fixtures.ListByProject(ProjectId, AfterUndo), 0);
		TestEqual(TEXT("calque retire"), Layers.ListByProject(ProjectId).Num(), 0);
	}

	if (TestTrue(TEXT("redo de l'import"), Undo.Redo(Error)))
	{
		TArray<FScenoFixture> AfterRedo;
		TestEqual(TEXT("fixtures revenues"), Fixtures.ListByProject(ProjectId, AfterRedo), 2);
		TestEqual(TEXT("calque revenu"), Layers.ListByProject(ProjectId).Num(), 1);
	}

	// --- re-import : aucun doublon -----------------------------------------
	const FScenoMvrImportResult Again = Importer.ImportFile(MvrTestDataPath(TEXT("Small.mvr")), Options);
	TestTrue(TEXT("re-import accepte"), Again.bSucceeded);
	TestEqual(TEXT("re-import n'ecrit rien"), Again.Imported, 0);
	TestEqual(TEXT("re-import reconnait les fixtures"), Again.Skipped, 2);
	TestEqual(TEXT("calque reutilise"), Again.ReusedLayers.Num(), 1);
	TestEqual(TEXT("calque non duplique"), Again.CreatedLayers.Num(), 0);

	// --- second fichier : deux calques, 4 fixtures -------------------------
	const FScenoMvrImportResult Wide = Importer.ImportFile(MvrTestDataPath(TEXT("Wide.mvr")), Options);
	if (!TestTrue(TEXT("import Wide.mvr reussi"), Wide.bSucceeded))
	{
		AddError(Wide.Error);
	}
	TestEqual(TEXT("4 fixtures lues"), Wide.FixturesFound, 4);
	TestEqual(TEXT("4 fixtures ecrites"), Wide.Imported, 4);
	TestEqual(TEXT("2 calques crees"), Wide.CreatedLayers.Num(), 2);
	TestEqual(TEXT("aucun type inconnu"), Wide.UnknownTypes, 0);

	TArray<FScenoFixture> All;
	TestEqual(TEXT("6 fixtures au total"), Fixtures.ListByProject(ProjectId, All), 6);
	TestEqual(TEXT("3 calques au total"), Layers.ListByProject(ProjectId).Num(), 3);

	const FScenoFixture* SecondUniverse = All.FindByPredicate([](const FScenoFixture& Fixture)
	{
		return Fixture.Universe == 4 && Fixture.Address == 17;
	});
	TestNotNull(TEXT("fixture univers 4 adresse 17"), SecondUniverse);

	// --- undo du second import ---------------------------------------------
	if (TestTrue(TEXT("undo du second import"), Undo.Undo(Error)))
	{
		TArray<FScenoFixture> Restored;
		TestEqual(TEXT("retour aux 2 fixtures du premier import"),
			Fixtures.ListByProject(ProjectId, Restored), 2);
		TestEqual(TEXT("retour au calque du premier import"),
			Layers.ListByProject(ProjectId).Num(), 1);
	}

	TestEqual(TEXT("resume lisible"), Small.Summary().Contains(TEXT("2 fixture(s)")), true);

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
