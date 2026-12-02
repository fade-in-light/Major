// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Project/ScenoUndoService.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeUndoTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	void CleanupUndoTestDirectory(const FString& Directory)
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	bool CreateUndoBase(FScenoDatabase& Database, FScenoFixture& OutFixture, FString& OutError)
	{
		FScenoProjectRepo Projects(Database);
		FScenoProject Project;
		Project.Name = TEXT("Projet undo");
		if (!Projects.Create(Project))
		{
			OutError = TEXT("creation du projet impossible");
			return false;
		}

		FScenoLayerRepo Layers(Database);
		FScenoLayer Layer;
		Layer.ProjectId = Project.Id;
		Layer.Name = TEXT("Scene");
		if (!Layers.Create(Layer))
		{
			OutError = TEXT("creation du calque impossible");
			return false;
		}

		FScenoFixtureRepo Fixtures(Database);
		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.undo.test");
		Type.Name = TEXT("Fixture undo");
		Type.Footprint = 16;
		if (!Fixtures.UpsertType(Type))
		{
			OutError = TEXT("creation du type impossible");
			return false;
		}

		OutFixture = FScenoFixture();
		OutFixture.ProjectId = Project.Id;
		OutFixture.LayerId = Layer.Id;
		OutFixture.TypeId = Type.Id;
		OutFixture.DmxMode = TEXT("Basic");
		OutFixture.Universe = 1;
		OutFixture.Address = 1;
		OutFixture.Location = FVector(0.0, 0.0, 400.0);
		if (!Fixtures.Insert(OutFixture))
		{
			OutError = TEXT("insertion de la fixture impossible");
			return false;
		}
		return true;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Undo.Service — une session, une pile : les commandes s'annulent et se retablissent.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoUndoServiceTest, "Sceno.Undo.Service",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoUndoServiceTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeUndoTestDirectory(TEXT("UndoService"));
	const FString Path = Directory / TEXT("undo.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Path, Error)))
	{
		CleanupUndoTestDirectory(Directory);
		return false;
	}

	FScenoFixture Fixture;
	if (!TestTrue(TEXT("base de test prete"), CreateUndoBase(Database, Fixture, Error)))
	{
		Database.Close();
		CleanupUndoTestDirectory(Directory);
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	const FVector Initial = Fixture.Location;
	const FVector Moved(500.0, 250.0, 420.0);

	FScenoUndoService Service;
	TestFalse(TEXT("service detache au depart"), Service.IsAttached());
	TestFalse(TEXT("rien a annuler sans projet"), Service.CanUndo());
	TestFalse(TEXT("annuler sans projet echoue"), Service.Undo(Error));
	TestTrue(TEXT("refus explique"), Error.Contains(TEXT("aucun projet")));

	Service.Attach(Database);
	TestTrue(TEXT("service branche"), Service.IsAttached());
	TestEqual(TEXT("historique vide a l'attache"), Service.NumUndo(), 0);
	if (!TestNotNull(TEXT("commandes disponibles"), Service.GetFixtureCommands()))
	{
		Service.Detach();
		Database.Close();
		CleanupUndoTestDirectory(Directory);
		return false;
	}

	// Une action utilisateur = une commande metier = une transaction annulable.
	TestEqual(TEXT("deplacement applique"),
		static_cast<int32>(Service.GetFixtureCommands()->Move(Fixture.Id, Moved,
			EScenoChangeOrigin::Viewport3D, Error)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	TestEqual(TEXT("une transaction empilee"), Service.NumUndo(), 1);
	TestTrue(TEXT("annulation possible"), Service.CanUndo());
	TestFalse(TEXT("rien a retablir"), Service.CanRedo());
	TestEqual(TEXT("resume lisible"), Service.GetHistorySummary(), FString(TEXT("undo=1 redo=0")));

	FScenoFixture AfterMove;
	TestTrue(TEXT("fixture relue apres deplacement"), Fixtures.GetById(Fixture.Id, AfterMove));
	TestTrue(TEXT("position deplacee"), AfterMove.Location.Equals(Moved, 0.01));

	// Undo : la valeur opposee est reappliquee en base.
	TestTrue(TEXT("annulation reussie"), Service.Undo(Error));
	FScenoFixture AfterUndo;
	TestTrue(TEXT("fixture relue apres annulation"), Fixtures.GetById(Fixture.Id, AfterUndo));
	TestTrue(TEXT("position initiale retrouvee"), AfterUndo.Location.Equals(Initial, 0.01));
	TestEqual(TEXT("pile d'undo vide"), Service.NumUndo(), 0);
	TestTrue(TEXT("retablissement possible"), Service.CanRedo());

	// Redo : l'etat d'apres la commande revient.
	TestTrue(TEXT("retablissement reussi"), Service.Redo(Error));
	FScenoFixture AfterRedo;
	TestTrue(TEXT("fixture relue apres retablissement"), Fixtures.GetById(Fixture.Id, AfterRedo));
	TestTrue(TEXT("position deplacee retrouvee"), AfterRedo.Location.Equals(Moved, 0.01));
	TestFalse(TEXT("plus rien a retablir"), Service.CanRedo());

	// Une nouvelle action apres un undo vide la pile de redo.
	TestTrue(TEXT("seconde annulation"), Service.Undo(Error));
	TestTrue(TEXT("reecriture"), Service.GetFixtureCommands()->Move(Fixture.Id, Initial + FVector(10.0, 0.0, 0.0),
		EScenoChangeOrigin::Viewport3D, Error) == EScenoCommandStatus::Applied);
	TestFalse(TEXT("redo vide par une nouvelle action"), Service.CanRedo());

	// Changement de projet : l'historique ne survit pas.
	Service.Detach();
	TestFalse(TEXT("service detache"), Service.IsAttached());
	TestFalse(TEXT("historique perdu"), Service.CanUndo());
	TestNull(TEXT("commandes retirees"), Service.GetFixtureCommands());

	Service.Attach(Database);
	TestEqual(TEXT("historique remis a zero"), Service.NumUndo(), 0);
	Service.Detach();

	Database.Close();
	CleanupUndoTestDirectory(Directory);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
