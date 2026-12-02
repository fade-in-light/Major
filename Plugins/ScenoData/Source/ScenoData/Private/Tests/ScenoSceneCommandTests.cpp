// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoGroupRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Scene/ScenoSceneCommands.h"

namespace
{
	FString MakeCmdTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/SceneCommands") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	void CleanupCmdTestDirectory(const FString& Directory)
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	bool CreateCmdProject(FScenoDatabase& Database, FString& OutProjectId)
	{
		FScenoProjectRepo Projects(Database);
		FScenoProject Project;
		Project.Name = TEXT("Projet commandes");
		if (!Projects.Create(Project))
		{
			return false;
		}
		OutProjectId = Project.Id;

		FScenoFixtureRepo Fixtures(Database);
		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.cmd.test");
		Type.Name = TEXT("Fixture commandes");
		Type.Footprint = 8;
		return Fixtures.UpsertType(Type);
	}

	bool CreateCmdLayer(FScenoLayerRepo& Layers, const FString& ProjectId, const FString& Name,
		FScenoLayer& OutLayer)
	{
		OutLayer = FScenoLayer();
		OutLayer.ProjectId = ProjectId;
		OutLayer.Name = Name;
		return Layers.Create(OutLayer);
	}

	bool CreateCmdFixture(FScenoFixtureRepo& Fixtures, const FString& ProjectId,
		const FString& LayerId, int32 Address, FScenoFixture& OutFixture)
	{
		OutFixture = FScenoFixture();
		OutFixture.ProjectId = ProjectId;
		OutFixture.LayerId = LayerId;
		OutFixture.TypeId = TEXT("type.cmd.test");
		OutFixture.DmxMode = TEXT("Basic");
		OutFixture.Universe = 1;
		OutFixture.Address = Address;
		return Fixtures.Insert(OutFixture);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Scene.Commands — ecritures de calques et de groupes passees par les
// commandes : validation, change set, entree d'undo par action.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoSceneCommandsTest, "Sceno.Scene.Commands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoSceneCommandsTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeCmdTestDirectory(TEXT("Commands"));
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("scene.db"), Error)))
	{
		CleanupCmdTestDirectory(Directory);
		return false;
	}

	FString ProjectId;
	if (!TestTrue(TEXT("projet cree"), CreateCmdProject(Database, ProjectId)))
	{
		CleanupCmdTestDirectory(Directory);
		return false;
	}

	FScenoChangeBus Bus;
	FScenoUndoStack Undo(Database, Bus);
	FScenoSceneCommands Commands(Database, Bus);
	Commands.SetUndoStack(&Undo);

	FScenoLayerRepo Layers(Database);
	FScenoFixtureRepo Fixtures(Database);
	FScenoGroupRepo Groups(Database);

	// --- creation annulable -------------------------------------------------
	FScenoLayer Main;
	Main.ProjectId = ProjectId;
	Main.Name = TEXT("Principal");
	Main.Color = TEXT("#3366CC");
	Main.SortOrder = 2;
	TestEqual(TEXT("creation de calque appliquee"),
		Commands.CreateLayer(Main, EScenoChangeOrigin::Listing, Error), EScenoCommandStatus::Applied);
	TestEqual(TEXT("creation = une entree d'undo"), Undo.NumUndo(), 1);

	if (!TestTrue(TEXT("undo de la creation"), Undo.Undo(Error)))
	{
		CleanupCmdTestDirectory(Directory);
		return false;
	}
	FScenoLayer Probe;
	TestFalse(TEXT("calque retire par l'undo"), Layers.GetById(Main.Id, Probe));

	TestTrue(TEXT("redo de la creation"), Undo.Redo(Error));
	TestTrue(TEXT("calque restaure"), Layers.GetById(Main.Id, Probe));
	TestEqual(TEXT("couleur conservee apres redo"), Probe.Color, FString(TEXT("#3366CC")));

	// --- couleur invalide : rien n'est ecrit --------------------------------
	const int32 UndoBeforeReject = Undo.NumUndo();
	TestEqual(TEXT("couleur invalide refusee"),
		Commands.SetLayerColor(Main.Id, TEXT("bleu"), EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);
	TestEqual(TEXT("refus = aucun undo"), Undo.NumUndo(), UndoBeforeReject);
	TestTrue(TEXT("lecture"), Layers.GetById(Main.Id, Probe));
	TestEqual(TEXT("couleur inchangee"), Probe.Color, FString(TEXT("#3366CC")));

	// --- renommage annulable ------------------------------------------------
	TestEqual(TEXT("renommage applique"),
		Commands.RenameLayer(Main.Id, TEXT("Face"), EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestTrue(TEXT("lecture apres renommage"), Layers.GetById(Main.Id, Probe));
	TestEqual(TEXT("nom ecrit"), Probe.Name, FString(TEXT("Face")));

	TestTrue(TEXT("undo du renommage"), Undo.Undo(Error));
	TestTrue(TEXT("lecture apres undo"), Layers.GetById(Main.Id, Probe));
	TestEqual(TEXT("nom restaure"), Probe.Name, FString(TEXT("Principal")));

	// --- verrou -------------------------------------------------------------
	FScenoLayer Back;
	TestTrue(TEXT("second calque"), CreateCmdLayer(Layers, ProjectId, TEXT("Fond"), Back));

	TestEqual(TEXT("verrou pose"),
		Commands.SetLayerLocked(Main.Id, true, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("renommage refuse sur calque verrouille"),
		Commands.RenameLayer(Main.Id, TEXT("Interdit"), EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	// Masquer reste permis : le verrou protege le contenu, pas la vue.
	TestEqual(TEXT("masquage permis sur calque verrouille"),
		Commands.SetLayerVisible(Main.Id, false, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestTrue(TEXT("lecture"), Layers.GetById(Main.Id, Probe));
	TestFalse(TEXT("visibilite ecrite"), Probe.bVisible);

	// --- rangement d'un lot ------------------------------------------------
	FScenoFixture A;
	FScenoFixture B;
	TestTrue(TEXT("fixture A"), CreateCmdFixture(Fixtures, ProjectId, Back.Id, 1, A));
	TestTrue(TEXT("fixture B"), CreateCmdFixture(Fixtures, ProjectId, Back.Id, 9, B));

	TestEqual(TEXT("rangement refuse sur calque verrouille"),
		Commands.AssignFixturesToLayer({ A.Id }, Main.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	TestEqual(TEXT("verrou retire"),
		Commands.SetLayerLocked(Main.Id, false, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);

	const int32 UndoBeforeAssign = Undo.NumUndo();
	TestEqual(TEXT("rangement applique"),
		Commands.AssignFixturesToLayer({ A.Id, B.Id }, Main.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("un lot = une entree d'undo"), Undo.NumUndo(), UndoBeforeAssign + 1);

	FScenoFixture Reload;
	TestTrue(TEXT("lecture A"), Fixtures.GetById(A.Id, Reload));
	TestEqual(TEXT("A rangee"), Reload.LayerId, Main.Id);

	TestTrue(TEXT("undo du rangement"), Undo.Undo(Error));
	TestTrue(TEXT("relecture A"), Fixtures.GetById(A.Id, Reload));
	TestEqual(TEXT("A revenue dans son calque"), Reload.LayerId, Back.Id);

	// --- suppression d'un calque habite ------------------------------------
	TestEqual(TEXT("suppression refusee sur calque habite"),
		Commands.DeleteLayer(Back.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	// --- suppression puis restauration -------------------------------------
	FScenoLayer Empty;
	TestTrue(TEXT("calque vide"), CreateCmdLayer(Layers, ProjectId, TEXT("Vide"), Empty));
	Empty.Color = TEXT("#AABBCC");
	Empty.SortOrder = 7;
	TestTrue(TEXT("couleur du calque vide"),
		Commands.SetLayerColor(Empty.Id, TEXT("#AABBCC"), EScenoChangeOrigin::Listing, Error)
			== EScenoCommandStatus::Applied);
	TestTrue(TEXT("ordre du calque vide"),
		Commands.SetLayerOrder(Empty.Id, 7, EScenoChangeOrigin::Listing, Error)
			== EScenoCommandStatus::Applied);

	TestEqual(TEXT("suppression appliquee"),
		Commands.DeleteLayer(Empty.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestFalse(TEXT("calque supprime"), Layers.GetById(Empty.Id, Probe));

	TestTrue(TEXT("undo de la suppression"), Undo.Undo(Error));
	if (TestTrue(TEXT("calque recree"), Layers.GetById(Empty.Id, Probe)))
	{
		TestEqual(TEXT("nom restaure"), Probe.Name, FString(TEXT("Vide")));
		TestEqual(TEXT("couleur restauree"), Probe.Color, FString(TEXT("#AABBCC")));
		TestEqual(TEXT("ordre restaure"), Probe.SortOrder, 7);
	}

	// --- groupes : creation, adhesion, retrait -----------------------------
	FScenoGroup Group;
	Group.ProjectId = ProjectId;
	Group.Name = TEXT("Face avant");
	TestEqual(TEXT("groupe cree"),
		Commands.CreateGroup(Group, EScenoChangeOrigin::Listing, Error), EScenoCommandStatus::Applied);

	TestEqual(TEXT("adhesion appliquee"),
		Commands.AddGroupMember(Group.Id, A.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestTrue(TEXT("A membre"), Groups.IsMember(Group.Id, A.Id));

	TestEqual(TEXT("adhesion idempotente"),
		Commands.AddGroupMember(Group.Id, A.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("une seule appartenance"), Groups.CountMembers(Group.Id), 1);

	TestTrue(TEXT("undo de l'adhesion"), Undo.Undo(Error));
	TestFalse(TEXT("A retiree"), Groups.IsMember(Group.Id, A.Id));

	TestTrue(TEXT("redo de l'adhesion"), Undo.Redo(Error));
	TestTrue(TEXT("A remise"), Groups.IsMember(Group.Id, A.Id));

	TestEqual(TEXT("retrait applique"),
		Commands.RemoveGroupMember(Group.Id, A.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestFalse(TEXT("A retiree"), Groups.IsMember(Group.Id, A.Id));
	TestTrue(TEXT("undo du retrait"), Undo.Undo(Error));
	TestTrue(TEXT("A revenue"), Groups.IsMember(Group.Id, A.Id));

	// --- suppression d'un groupe habite ------------------------------------
	TestEqual(TEXT("suppression refusee sur groupe non vide"),
		Commands.DeleteGroup(Group.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	TestTrue(TEXT("vidage du groupe"),
		Commands.RemoveGroupMember(Group.Id, A.Id, EScenoChangeOrigin::Listing, Error)
			== EScenoCommandStatus::Applied);
	TestEqual(TEXT("suppression du groupe vide"),
		Commands.DeleteGroup(Group.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	FScenoGroup GroupProbe;
	TestFalse(TEXT("groupe supprime"), Groups.GetById(Group.Id, GroupProbe));

	TestTrue(TEXT("undo de la suppression du groupe"), Undo.Undo(Error));
	if (TestTrue(TEXT("groupe recree"), Groups.GetById(Group.Id, GroupProbe)))
	{
		TestEqual(TEXT("nom du groupe restaure"), GroupProbe.Name, FString(TEXT("Face avant")));
	}

	Database.Close();
	CleanupCmdTestDirectory(Directory);
	return true;
}

#endif
