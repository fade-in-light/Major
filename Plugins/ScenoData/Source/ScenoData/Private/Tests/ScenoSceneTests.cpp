// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoGroupRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Scene/ScenoSceneModel.h"

namespace
{
	FString MakeSceneTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Scene") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	void CleanupSceneTestDirectory(const FString& Directory)
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	bool CreateSceneProject(FScenoDatabase& Database, FString& OutProjectId, FString& OutError)
	{
		FScenoProjectRepo Projects(Database);
		FScenoProject Project;
		Project.Name = TEXT("Projet scene");
		if (!Projects.Create(Project))
		{
			OutError = TEXT("projet impossible");
			return false;
		}
		OutProjectId = Project.Id;

		FScenoFixtureRepo Fixtures(Database);
		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.scene.test");
		Type.Name = TEXT("Fixture scene");
		Type.Footprint = 16;
		if (!Fixtures.UpsertType(Type))
		{
			OutError = TEXT("type impossible");
			return false;
		}
		return true;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Scene.Layers — CRUD, verrou, couleur, visibilite et rangement.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoSceneLayersTest, "Sceno.Scene.Layers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoSceneLayersTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeSceneTestDirectory(TEXT("Layers"));
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("scene.db"), Error)))
	{
		CleanupSceneTestDirectory(Directory);
		return false;
	}

	FString ProjectId;
	if (!TestTrue(TEXT("projet pret"), CreateSceneProject(Database, ProjectId, Error)))
	{
		Database.Close();
		CleanupSceneTestDirectory(Directory);
		return false;
	}

	FScenoSceneModel Scene(Database);
	TestEqual(TEXT("aucun calque au depart"), Scene.GetLayers(ProjectId).Num(), 0);

	// Trois calques, ordre volontairement melange.
	TArray<FScenoLayer> Layers;
	const TCHAR* Names[] = { TEXT("Pont 2"), TEXT("Sol"), TEXT("Lateral" ) };
	const int32 Orders[] = { 2, 0, 1 };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FScenoLayer Layer;
		Layer.ProjectId = ProjectId;
		Layer.Name = Names[Index];
		Layer.SortOrder = Orders[Index];
		Layer.Color = TEXT("#3366FF");
		TestTrue(TEXT("calque cree"), Scene.CreateLayer(Layer));
		Layers.Add(Layer);
	}

	TArray<FScenoLayer> Listed = Scene.GetLayers(ProjectId);
	TestEqual(TEXT("trois calques"), Listed.Num(), 3);
	if (Listed.Num() == 3)
	{
		TestEqual(TEXT("tri par ordre : premier"), Listed[0].Name, FString(TEXT("Sol")));
		TestEqual(TEXT("tri par ordre : deuxieme"), Listed[1].Name, FString(TEXT("Lateral")));
		TestEqual(TEXT("tri par ordre : troisieme"), Listed[2].Name, FString(TEXT("Pont 2")));
		TestEqual(TEXT("couleur conservee"), Listed[0].Color, FString(TEXT("#3366FF")));
		TestTrue(TEXT("visible par defaut"), Listed[0].bVisible);
		TestFalse(TEXT("non verrouille par defaut"), Listed[0].bLocked);
	}

	// Renommage et couleur.
	TestTrue(TEXT("renommage"), Scene.RenameLayer(Layers[0].Id, TEXT("Pont 2 renomme"), Error));
	TestFalse(TEXT("couleur invalide refusee"), Scene.SetLayerColor(Layers[0].Id, TEXT("bleu"), Error));
	TestTrue(TEXT("refus de couleur explique"), Error.Contains(TEXT("RRGGBB")));
	TestTrue(TEXT("couleur valide acceptee"), Scene.SetLayerColor(Layers[0].Id, TEXT("#00ff00"), Error));

	// Fixtures : deux dans le calque 0 (Pont 2), une dans le calque 1 (Sol).
	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Placed;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = ProjectId;
		Fixture.LayerId = Index < 2 ? Layers[0].Id : Layers[1].Id;
		Fixture.TypeId = TEXT("type.scene.test");
		Fixture.Universe = 1;
		Fixture.Address = 1 + Index * 16;
		TestTrue(TEXT("fixture creee"), Fixtures.Insert(Fixture));
		Placed.Add(Fixture);
	}
	TestEqual(TEXT("trois fixtures visibles"), Scene.VisibleFixtures(ProjectId).Num(), 3);

	// Masquer un calque masque ses fixtures sans les desaffecter.
	TestTrue(TEXT("calque masque"), Scene.SetLayerVisible(Layers[1].Id, false, Error));
	TestEqual(TEXT("deux fixtures visibles"), Scene.VisibleFixtures(ProjectId).Num(), 2);
	FScenoFixture Hidden;
	TestTrue(TEXT("fixture relue"), Fixtures.GetById(Placed[2].Id, Hidden));
	TestEqual(TEXT("appartenance conservee"), Hidden.LayerId, Layers[1].Id);

	// Persistance : une instance neuve lit la visibilite.
	FScenoSceneModel Reloaded(Database);
	FScenoLayer ReloadedLayer;
	TestTrue(TEXT("calque relu"), Reloaded.GetLayer(Layers[1].Id, ReloadedLayer));
	TestFalse(TEXT("visibilite persistee"), ReloadedLayer.bVisible);

	// Verrou : affectation, renommage et suppression refuses ; visibilite toujours permise.
	TestTrue(TEXT("verrou pose"), Scene.SetLayerLocked(Layers[0].Id, true, Error));
	TestEqual(TEXT("affectation refusee sur calque verrouille"),
		Scene.AssignFixtures({ Placed[2].Id }, Layers[0].Id, Error), 0);
	TestTrue(TEXT("refus de verrou explique"), Error.Contains(TEXT("verrouille")));
	TestFalse(TEXT("renommage refuse"), Scene.RenameLayer(Layers[0].Id, TEXT("Autre"), Error));
	TestFalse(TEXT("suppression refusee"), Scene.DeleteLayer(Layers[0].Id, Error));
	TestTrue(TEXT("masquage encore permis"), Scene.SetLayerVisible(Layers[0].Id, false, Error));
	TestTrue(TEXT("visibilite retablie"), Scene.SetLayerVisible(Layers[0].Id, true, Error));
	TestTrue(TEXT("deverrouillage"), Scene.SetLayerLocked(Layers[0].Id, false, Error));

	// Suppression d'un calque non vide : refusee tant que les fixtures y sont.
	TestFalse(TEXT("calque non vide refuse"), Scene.DeleteLayer(Layers[0].Id, Error));
	TestTrue(TEXT("refus explique"), Error.Contains(TEXT("non vide")));

	// On deplace les fixtures puis on supprime : le calque vide part.
	TestEqual(TEXT("deux fixtures deplacees"),
		Scene.AssignFixtures({ Placed[0].Id, Placed[1].Id }, Layers[2].Id, Error), 2);
	TestTrue(TEXT("calque vide supprime"), Scene.DeleteLayer(Layers[0].Id, Error));
	TestEqual(TEXT("deux calques restants"), Scene.GetLayers(ProjectId).Num(), 2);

	Database.Close();
	CleanupSceneTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Scene.Groups — selection nommee, orthogonale au calque.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoSceneGroupsTest, "Sceno.Scene.Groups",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoSceneGroupsTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeSceneTestDirectory(TEXT("Groups"));
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("scene.db"), Error)))
	{
		CleanupSceneTestDirectory(Directory);
		return false;
	}

	FString ProjectId;
	if (!TestTrue(TEXT("projet pret"), CreateSceneProject(Database, ProjectId, Error)))
	{
		Database.Close();
		CleanupSceneTestDirectory(Directory);
		return false;
	}

	FScenoGroupRepo Groups(Database);
	FScenoGroup Lateral;
	Lateral.ProjectId = ProjectId;
	Lateral.Name = TEXT("Groupe A - lateral jardin");
	Lateral.SortOrder = 1;
	TestTrue(TEXT("groupe cree"), Groups.Create(Lateral));

	FScenoGroup Front;
	Front.ProjectId = ProjectId;
	Front.Name = TEXT("Groupe B - face");
	Front.SortOrder = 0;
	TestTrue(TEXT("second groupe cree"), Groups.Create(Front));

	FScenoGroup Unnamed;
	Unnamed.ProjectId = ProjectId;
	Unnamed.Name = TEXT("   ");
	TestFalse(TEXT("groupe sans nom refuse"), Groups.Create(Unnamed));

	// Appartenance multiple et idempotente.
	TestTrue(TEXT("membre ajoute"), Groups.AddMember(Lateral.Id, TEXT("fx-1")));
	TestTrue(TEXT("second membre"), Groups.AddMember(Lateral.Id, TEXT("fx-2")));
	TestTrue(TEXT("doublon accepte sans erreur"), Groups.AddMember(Lateral.Id, TEXT("fx-1")));
	TestEqual(TEXT("deux membres seulement"), Groups.CountMembers(Lateral.Id), 2);
	TestTrue(TEXT("est membre"), Groups.IsMember(Lateral.Id, TEXT("fx-2")));
	TestFalse(TEXT("pas membre"), Groups.IsMember(Front.Id, TEXT("fx-2")));

	// Une fixture hors du groupe peut etre dans un autre : les groupes ne s'excluent pas.
	TestTrue(TEXT("meme fixture dans deux groupes"), Groups.AddMember(Front.Id, TEXT("fx-2")));
	TestEqual(TEXT("membre du second groupe"), Groups.CountMembers(Front.Id), 1);

	TArray<FString> Members = Groups.ListMembers(Lateral.Id);
	TestEqual(TEXT("liste triee"), Members.Num(), 2);
	if (Members.Num() == 2)
	{
		TestEqual(TEXT("premier identifiant"), Members[0], FString(TEXT("fx-1")));
		TestEqual(TEXT("second identifiant"), Members[1], FString(TEXT("fx-2")));
	}

	TestTrue(TEXT("retrait"), Groups.RemoveMember(Lateral.Id, TEXT("fx-1")));
	TestEqual(TEXT("un membre restant"), Groups.CountMembers(Lateral.Id), 1);

	// Tri par ordre puis nom.
	TArray<FScenoGroup> Listed = Groups.ListByProject(ProjectId);
	TestEqual(TEXT("deux groupes"), Listed.Num(), 2);
	if (Listed.Num() == 2)
	{
		TestEqual(TEXT("ordre : face d'abord"), Listed[0].Name, FString(TEXT("Groupe B - face")));
		TestEqual(TEXT("ordre : lateral ensuite"), Listed[1].Name, FString(TEXT("Groupe A - lateral jardin")));
	}

	// Suppression d'une fixture : ses appartenances partent.
	TestEqual(TEXT("appartenance retiree de tous les groupes"),
		Groups.RemoveMembershipsForFixture(TEXT("fx-2")), 2);
	TestEqual(TEXT("plus de membre"), Groups.CountMembers(Lateral.Id), 0);

	// Suppression du groupe : appartenances effacees.
	TestTrue(TEXT("membre re-ajoute"), Groups.AddMember(Front.Id, TEXT("fx-3")));
	TestTrue(TEXT("groupe supprime"), Groups.Delete(Front.Id));
	TestEqual(TEXT("un seul groupe restant"), Groups.ListByProject(ProjectId).Num(), 1);
	TestEqual(TEXT("appartenances effacees"), Groups.CountMembers(Front.Id), 0);

	Database.Close();
	CleanupSceneTestDirectory(Directory);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
