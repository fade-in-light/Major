// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "MVR/ScenoMvrImporter.h"
#include "Misc/Paths.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeRealMvrTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/MvrReal") /
			FString::Printf(TEXT("real-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	bool CreateRealMvrProject(FScenoDatabase& Database, FString& OutProjectId)
	{
		FScenoProjectRepo Projects(Database);
		FScenoProject Project;
		Project.Name = TEXT("Projet MVR reel");
		if (!Projects.Create(Project))
		{
			return false;
		}
		OutProjectId = Project.Id;

		FScenoFixtureRepo Fixtures(Database);
		const TCHAR* TypeNames[] = { TEXT("Robe Lighting@Robin Esprite"), TEXT("Robe Lighting@Robin Spiider") };
		for (const TCHAR* Name : TypeNames)
		{
			FScenoFixtureTypeRow Type;
			Type.Id = FString::Printf(TEXT("type.mvr.%s"), *FString(Name).Replace(TEXT("@"), TEXT(".")).ToLower());
			Type.Name = Name;
			Type.Manufacturer = TEXT("MVR");
			// Footprint 1 : le fichier de test n'a plus ses GDTF, on ne veut pas inventer un
			// footprint qui ferait refuser le patch reel.
			Type.Footprint = 1;
			if (!Fixtures.UpsertType(Type))
			{
				return false;
			}
		}
		return true;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Catalog.MvrReal — export grandMA3 reel (146 fixtures, 25 calques,
// matrices et adresses absolues) : lecture, patch, unites, specs, duree, undo.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMvrRealTest, "Sceno.Catalog.MvrReal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoMvrRealTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeRealMvrTestDirectory();
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("real.db"), Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FString ProjectId;
	if (!TestTrue(TEXT("projet cree"), CreateRealMvrProject(Database, ProjectId)))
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

	const FString File = FPaths::ConvertRelativePathToFull(
		FPaths::ProjectPluginsDir() / TEXT("ScenoCAD/TestData/MVR/FestivalGrandMA3.mvr"));

	const double StartSeconds = FPlatformTime::Seconds();
	const FScenoMvrImportResult Result = Importer.ImportFile(File, Options);
	const double DurationMs = (FPlatformTime::Seconds() - StartSeconds) * 1000.0;

	if (!TestTrue(TEXT("import du MVR reel reussi"), Result.bSucceeded))
	{
		AddError(Result.Error);
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	// --- inventaire ---------------------------------------------------------
	TestEqual(TEXT("146 fixtures lues"), Result.FixturesFound, 146);
	TestEqual(TEXT("146 fixtures ecrites"), Result.Imported, 146);
	TestEqual(TEXT("aucune fixture perdue"), Result.Skipped, 0);
	TestEqual(TEXT("25 calques crees"), Result.CreatedLayers.Num(), 25);

	// 146 - 3 Esprite - 44 Spiider = 99 fixtures sans type en bibliotheque.
	TestEqual(TEXT("99 types inconnus"), Result.UnknownTypes, 99);
	TestTrue(TEXT("spec sans extension listee"),
		Result.UnknownTypeSpecs.Contains(FString(TEXT("Cluster S2"))));
	TestTrue(TEXT("spec personnalisee listee"),
		Result.UnknownTypeSpecs.Contains(FString(TEXT("Custom@Roxx_Cluster_B4_FC.gdtf"))));

	TArray<FScenoFixture> Stored;
	TestEqual(TEXT("146 fixtures en base"), Fixtures.ListByProject(ProjectId, Stored), 146);
	TestEqual(TEXT("25 calques en base"), Layers.ListByProject(ProjectId).Num(), 25);

	// --- spec GDTF resolue --------------------------------------------------
	const FString EspriteTypeId = FString::Printf(TEXT("type.mvr.%s"),
		*FString(TEXT("Robe Lighting@Robin Esprite")).Replace(TEXT("@"), TEXT(".")).ToLower());

	const FScenoFixture* Esprite = Stored.FindByPredicate([&EspriteTypeId](const FScenoFixture& F)
	{
		return F.TypeId == EspriteTypeId;
	});
	if (TestNotNull(TEXT("fixtures Esprite sur leur type"), Esprite))
	{
		TestEqual(TEXT("adresse absolue 20993 -> univers"), Esprite->Universe, 42);
		TestEqual(TEXT("adresse absolue 20993 -> adresse"), Esprite->Address, 1);
		TestEqual(TEXT("mode lu"), Esprite->DmxMode, FString(TEXT("Mode 1 - Standard 16 bit")));
		// Matrice {-1500,-1000,8524} mm, sans miroir : le fichier porte le repere du modele.
		TestEqual(TEXT("X (cm)"), static_cast<float>(Esprite->Location.X), -150.0f, 0.5f);
		TestEqual(TEXT("Y (cm)"), static_cast<float>(Esprite->Location.Y), -100.0f, 0.5f);
		TestEqual(TEXT("Z (cm)"), static_cast<float>(Esprite->Location.Z), 852.4f, 0.5f);
		// Matrice {-1,0,0}{0,-1,0} : demi-tour.
		TestEqual(TEXT("lacet"), static_cast<float>(FMath::Abs(Esprite->Rotation.Yaw)), 180.0f, 0.5f);
	}

	// --- rotation a 90 degres ----------------------------------------------
	const FScenoFixture* Spiider = Stored.FindByPredicate([](const FScenoFixture& F)
	{
		return F.Universe == 41 && F.Address == 190;
	});
	if (TestNotNull(TEXT("Spiider univers 41 adresse 190"), Spiider))
	{
		// Matrice {0,1,0}{-1,0,0} : 90 degres, signe conserve.
		TestEqual(TEXT("lacet 90"), static_cast<float>(Spiider->Rotation.Yaw), 90.0f, 0.5f);
		TestEqual(TEXT("X (cm)"), static_cast<float>(Spiider->Location.X), 482.3f, 0.5f);
		TestEqual(TEXT("Y (cm)"), static_cast<float>(Spiider->Location.Y), -200.0f, 0.5f);
	}

	// --- duree --------------------------------------------------------------
	UE_LOG(LogTemp, Display, TEXT("[ScenoImport] test MVR reel : 146 fixtures en %.0f ms"), DurationMs);
	TestTrue(TEXT("146 fixtures importees en moins de 5 s"), DurationMs < 5000.0);

	// --- re-import puis annulation -----------------------------------------
	const FScenoMvrImportResult Again = Importer.ImportFile(File, Options);
	TestEqual(TEXT("re-import sans doublon"), Again.Imported, 0);
	TestEqual(TEXT("146 fixtures reconnues"), Again.Skipped, 146);

	// Un re-import qui ne reconnait que des fixtures existantes n'ecrit rien : aucune entree
	// d'undo ne doit apparaitre.
	TestEqual(TEXT("re-import sans entree d'undo"), Undo.NumUndo(), 1);

	if (TestTrue(TEXT("undo de l'import"), Undo.Undo(Error)))
	{
		TArray<FScenoFixture> AfterUndo;
		TestEqual(TEXT("undo retire les 146 fixtures"),
			Fixtures.ListByProject(ProjectId, AfterUndo), 0);
		TestEqual(TEXT("undo retire les 25 calques"), Layers.ListByProject(ProjectId).Num(), 0);
	}

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
