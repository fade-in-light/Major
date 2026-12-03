// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "Export/ScenoSnapshot.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Project/ScenoProjectManager.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoPowerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeSnapshotTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
			FString::Printf(TEXT("Snapshots-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	FScenoFixture MakeSnapshotFixture(const FString& ProjectId, const FString& LayerId,
		const FString& TypeId, const FString& CircuitId, double X, int32 Address)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = ProjectId;
		Fixture.LayerId = LayerId;
		Fixture.TypeId = TypeId;
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1;
		Fixture.Address = Address;
		Fixture.Location = FVector(X, 100.0, 0.0);
		Fixture.CircuitId = CircuitId;
		return Fixture;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Snapshot.Versions — nomme, liste, compare et restaure sans corruption.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoSnapshotVersionsTest, "Sceno.Snapshot.Versions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoSnapshotVersionsTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeSnapshotTestDirectory();
	const FString DatabasePath = Directory / TEXT("snapshots.db");
	const FString RecentsIni = Directory / TEXT("recents.ini");

	FScenoProjectManager Manager(RecentsIni);
	FString Error;
	if (!TestTrue(TEXT("projet cree"), Manager.NewProject(TEXT("Projet snapshots"), DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}
	FScenoDatabase& Database = Manager.GetDatabase();
	const FString ProjectId = Manager.GetProject().Id;

	FScenoLayerRepo LayerRepo(Database);
	TArray<FScenoLayer> Layers = LayerRepo.ListByProject(ProjectId);
	if (!TestEqual(TEXT("un calque initial"), Layers.Num(), 1))
	{
		Manager.CloseProject(Error);
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}
	const FString LayerId = Layers[0].Id;
	const FString LayerName = Layers[0].Name;

	FScenoFixtureRepo FixtureRepo(Database);
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.snapshot.test");
	Type.Name = TEXT("Fixture snapshot");
	Type.Manufacturer = TEXT("Sceno");
	Type.Footprint = 16;
	Type.GdtfBlob = { 1, 2, 3, 4 };
	TestTrue(TEXT("type cree"), FixtureRepo.UpsertType(Type));

	// Type global present dans le snapshot mais utilise par aucune fixture du projet.
	FScenoFixtureTypeRow UnrelatedType;
	UnrelatedType.Id = TEXT("type.snapshot.unused");
	UnrelatedType.Name = TEXT("Type global non utilise");
	UnrelatedType.Manufacturer = TEXT("Sceno");
	UnrelatedType.Footprint = 4;
	UnrelatedType.GdtfBlob = { 9, 9 };
	TestTrue(TEXT("type global non utilise cree"), FixtureRepo.UpsertType(UnrelatedType));

	FScenoPowerRepo PowerRepo(Database);
	FScenoCircuit Circuit;
	Circuit.ProjectId = ProjectId;
	Circuit.Name = TEXT("Circuit snapshot");
	Circuit.Phase = TEXT("L1");
	Circuit.Voltage = 230.0;
	Circuit.BreakerAmps = 16.0;
	TestTrue(TEXT("circuit cree"), PowerRepo.Create(Circuit));

	FScenoFixture First = MakeSnapshotFixture(ProjectId, LayerId, Type.Id, Circuit.Id, 100.0, 1);
	TestTrue(TEXT("fixture initiale"), FixtureRepo.Insert(First));

	FScenoCableRepo CableRepo(Database);
	FScenoCable Cable;
	Cable.ProjectId = ProjectId;
	Cable.FromFixture = First.Id;
	Cable.ToFixture = First.Id;
	Cable.Connector = TEXT("PowerCON");
	Cable.LengthM = 2.0;
	TestTrue(TEXT("cable initial"), CableRepo.Create(Cable));

	FScenoSnapshotInfo FirstInfo;
	TestTrue(TEXT("snapshot 1 cree"), ScenoSnapshots::Create(Database, ProjectId, TEXT("Avant modification"),
		FirstInfo, Error));
	TestTrue(TEXT("fichier snapshot present"), IFileManager::Get().FileExists(*FirstInfo.Path));
	TestEqual(TEXT("nom snapshot"), FirstInfo.Name, FString(TEXT("Avant modification")));
	TestEqual(TEXT("fixtures du snapshot"), FirstInfo.Fixtures, 1);

	// La fiche globale evolue apres le snapshot : la restauration ne doit pas la ramener
	// a son ancien etat puisqu'aucune fixture du snapshot ne l'utilise.
	FScenoFixtureTypeRow UpdatedUnrelated = UnrelatedType;
	UpdatedUnrelated.Name = TEXT("Type global mis a jour");
	UpdatedUnrelated.Footprint = 24;
	UpdatedUnrelated.GdtfBlob = { 5, 6, 7 };
	TestTrue(TEXT("type global non utilise mis a jour"), FixtureRepo.UpsertType(UpdatedUnrelated));

	TArray<FScenoSnapshotInfo> Infos;
	TArray<FString> Warnings;
	TestEqual(TEXT("un snapshot liste"), ScenoSnapshots::List(ProjectId, Infos, Warnings), 1);
	TestEqual(TEXT("aucun avertissement"), Warnings.Num(), 0);

	// Modification de la scene apres le premier snapshot.
	FScenoFixture Stored;
	TestTrue(TEXT("fixture relue"), FixtureRepo.GetById(First.Id, Stored));
	Stored.Location = FVector(900.0, 100.0, 0.0);
	TestTrue(TEXT("fixture deplacee"), FixtureRepo.Update(Stored));
	FScenoFixture Second = MakeSnapshotFixture(ProjectId, LayerId, Type.Id, Circuit.Id, 500.0, 17);
	TestTrue(TEXT("seconde fixture"), FixtureRepo.Insert(Second));

	FScenoSnapshotInfo SecondInfo;
	TestTrue(TEXT("snapshot 2 cree"), ScenoSnapshots::Create(Database, ProjectId, TEXT("Apres modification"),
		SecondInfo, Error));
	TestEqual(TEXT("deux snapshots listes"), ScenoSnapshots::List(ProjectId, Infos, Warnings), 2);
	TestNotEqual(TEXT("identifiants distincts"), FirstInfo.Id, SecondInfo.Id);

	TArray<FString> Lines;
	TestTrue(TEXT("comparaison au courant"), ScenoSnapshots::CompareToCurrent(Database, ProjectId,
		FirstInfo.Path, Lines, Error));
	TestTrue(TEXT("difference de nombre de fixtures"),
		FString::Join(Lines, TEXT("\n")).Contains(TEXT("Fixtures : 1 -> 2")));
	TestTrue(TEXT("difference de position"),
		FString::Join(Lines, TEXT("\n")).Contains(TEXT("position")));
	TestTrue(TEXT("fixture ajoutee signalee"),
		FString::Join(Lines, TEXT("\n")).Contains(TEXT("+ fixture ajoutee")));

	FScenoSceneSnapshot BeforeScene;
	FScenoSceneSnapshot AfterScene;
	FScenoSnapshotInfo Info;
	TestTrue(TEXT("snapshot 1 relu"), ScenoSnapshots::Load(FirstInfo.Path, BeforeScene, Info, Error));
	TestTrue(TEXT("snapshot 2 relu"), ScenoSnapshots::Load(SecondInfo.Path, AfterScene, Info, Error));
	ScenoSnapshots::Compare(BeforeScene, AfterScene, Lines);
	TestTrue(TEXT("comparaison compte les fixtures"),
		FString::Join(Lines, TEXT("\n")).Contains(TEXT("Fixtures : 1 -> 2")));

	// Restauration du premier snapshot : la scene doit revenir exactement a cet etat.
	TestTrue(TEXT("restauration"), ScenoSnapshots::Restore(Database, ProjectId, FirstInfo.Path, Error));

	TArray<FScenoFixture> RestoredFixtures;
	TestEqual(TEXT("une fixture apres restauration"),
		FixtureRepo.ListByProject(ProjectId, RestoredFixtures), 1);
	FScenoFixture Restored;
	TestTrue(TEXT("fixture restauree retrouvee"), FixtureRepo.GetById(First.Id, Restored));
	TestTrue(TEXT("position restauree"),
		Restored.Location.Equals(FVector(100.0, 100.0, 0.0), 0.1));
	TArray<FScenoCable> RestoredCables;
	TestEqual(TEXT("cable restaure"), CableRepo.ListByProject(ProjectId, RestoredCables), 1);

	FScenoLayer RestoredLayer;
	TestTrue(TEXT("calque restaure"), LayerRepo.GetById(LayerId, RestoredLayer));
	TestEqual(TEXT("nom du calque restaure"), RestoredLayer.Name, LayerName);
	FScenoFixtureTypeRow RestoredType;
	TestTrue(TEXT("type restaure"), FixtureRepo.GetType(Type.Id, RestoredType));
	TestEqual(TEXT("blob GDTF conserve"), RestoredType.GdtfBlob.Num(), 4);
	FScenoFixtureTypeRow PreservedUnrelated;
	TestTrue(TEXT("type global non concerne toujours present"),
		FixtureRepo.GetType(UnrelatedType.Id, PreservedUnrelated));
	TestEqual(TEXT("nom du type non concerne conserve"), PreservedUnrelated.Name,
		FString(TEXT("Type global mis a jour")));
	TestEqual(TEXT("footprint du type non concerne conserve"), PreservedUnrelated.Footprint, 24);
	TestEqual(TEXT("blob du type non concerne conserve"), PreservedUnrelated.GdtfBlob.Num(), 3);

	// Un snapshot corrompu est refuse et ne modifie pas la scene restauree.
	const FString BadPath = FirstInfo.Path + TEXT(".bad.json");
	FString Json;
	TestTrue(TEXT("lecture du bon snapshot"), FFileHelper::LoadFileToString(Json, *FirstInfo.Path));
	Json.ReplaceInline(TEXT("\"fixtures\""), TEXT("\"fixtures_corrompues\""));
	TestTrue(TEXT("snapshot corrompu ecrit"), FFileHelper::SaveStringToFile(Json, *BadPath,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	TestFalse(TEXT("restauration corrompue refusee"),
		ScenoSnapshots::Restore(Database, ProjectId, BadPath, Error));
	TestEqual(TEXT("scene intacte apres refus"), FixtureRepo.CountByProject(ProjectId), 1);

	TestTrue(TEXT("suppression du fichier"), ScenoSnapshots::DeleteFile(BadPath, Error));

	Manager.CloseProject(Error);
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	IFileManager::Get().DeleteDirectory(*ScenoSnapshots::GetDirectory(ProjectId), false, true);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Snapshot.RestoreRollback — une erreur SQLite en cours de restauration
// annule les suppressions et recreations deja faites.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoSnapshotRestoreRollbackTest,
	"Sceno.Snapshot.RestoreRollback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoSnapshotRestoreRollbackTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeSnapshotTestDirectory();
	const FString DatabasePath = Directory / TEXT("rollback.db");
	const FString RecentsIni = Directory / TEXT("recents.ini");

	FScenoProjectManager Manager(RecentsIni);
	FString Error;
	if (!TestTrue(TEXT("projet cree"), Manager.NewProject(TEXT("Projet rollback"), DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}
	FScenoDatabase& Database = Manager.GetDatabase();
	FScenoProjectRepo Projects(Database);
	const FString ProjectId = Manager.GetProject().Id;

	FScenoLayerRepo LayerRepo(Database);
	TArray<FScenoLayer> Layers = LayerRepo.ListByProject(ProjectId);
	if (!TestEqual(TEXT("un calque initial"), Layers.Num(), 1))
	{
		Manager.CloseProject(Error);
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}
	const FString LayerId = Layers[0].Id;

	FScenoFixtureRepo FixtureRepo(Database);
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.rollback.test");
	Type.Name = TEXT("Fixture rollback");
	Type.Manufacturer = TEXT("Sceno");
	Type.Footprint = 16;
	Type.GdtfBlob = { 1, 2, 3, 4 };
	TestTrue(TEXT("type cree"), FixtureRepo.UpsertType(Type));

	FScenoPowerRepo PowerRepo(Database);
	FScenoCircuit Circuit;
	Circuit.ProjectId = ProjectId;
	Circuit.Name = TEXT("Circuit rollback");
	Circuit.Phase = TEXT("L1");
	Circuit.Voltage = 230.0;
	Circuit.BreakerAmps = 16.0;
	TestTrue(TEXT("circuit cree"), PowerRepo.Create(Circuit));

	FScenoFixture First = MakeSnapshotFixture(ProjectId, LayerId, Type.Id, Circuit.Id, 100.0, 1);
	TestTrue(TEXT("fixture initiale"), FixtureRepo.Insert(First));

	FScenoCableRepo CableRepo(Database);
	FScenoCable Cable;
	Cable.ProjectId = ProjectId;
	Cable.FromFixture = First.Id;
	Cable.ToFixture = First.Id;
	Cable.Connector = TEXT("PowerCON");
	Cable.LengthM = 2.0;
	TestTrue(TEXT("cable initial"), CableRepo.Create(Cable));

	FScenoSnapshotInfo Info;
	TestTrue(TEXT("snapshot cree"), ScenoSnapshots::Create(Database, ProjectId,
		TEXT("Etat de reference"), Info, Error));

	// Etat courant modifie apres le snapshot : c'est lui que le rollback doit conserver.
	FScenoFixture Moved;
	TestTrue(TEXT("fixture relue"), FixtureRepo.GetById(First.Id, Moved));
	Moved.Location = FVector(700.0, 100.0, 0.0);
	TestTrue(TEXT("fixture deplacee"), FixtureRepo.Update(Moved));
	FScenoFixture Extra = MakeSnapshotFixture(ProjectId, LayerId, Type.Id, Circuit.Id, 800.0, 17);
	TestTrue(TEXT("fixture supplementaire"), FixtureRepo.Insert(Extra));
	FScenoCable ExtraCable;
	ExtraCable.ProjectId = ProjectId;
	ExtraCable.FromFixture = First.Id;
	ExtraCable.ToFixture = Extra.Id;
	ExtraCable.Connector = TEXT("XLR5");
	ExtraCable.LengthM = 3.0;
	TestTrue(TEXT("cable supplementaire"), CableRepo.Create(ExtraCable));
	FScenoProject CurrentProject;
	TestTrue(TEXT("projet relu"), Projects.GetById(ProjectId, CurrentProject));
	CurrentProject.Name = TEXT("Nom courant");
	TestTrue(TEXT("projet renomme"), Projects.Update(CurrentProject));

	// Un autre projet possede deja l'identifiant du cable du snapshot. La restauration
	// supprime puis recree les fixtures avant d'echouer sur la contrainte de cle primaire.
	FScenoProject ForeignProject;
	ForeignProject.Name = TEXT("Projet voisin");
	TestTrue(TEXT("projet voisin cree"), Projects.Create(ForeignProject));
	FScenoLayer ForeignLayer;
	ForeignLayer.ProjectId = ForeignProject.Id;
	ForeignLayer.Name = TEXT("Calque voisin");
	TestTrue(TEXT("calque voisin cree"), LayerRepo.Create(ForeignLayer));
	FScenoFixture ForeignA = MakeSnapshotFixture(ForeignProject.Id, ForeignLayer.Id, Type.Id,
		FString(), 1000.0, 1);
	FScenoFixture ForeignB = MakeSnapshotFixture(ForeignProject.Id, ForeignLayer.Id, Type.Id,
		FString(), 1100.0, 17);
	TestTrue(TEXT("fixture voisine A"), FixtureRepo.Insert(ForeignA));
	TestTrue(TEXT("fixture voisine B"), FixtureRepo.Insert(ForeignB));
	const FString CollisionCableId = TEXT("cable.rollback.collision");
	FScenoCable ForeignCable;
	ForeignCable.Id = CollisionCableId;
	ForeignCable.ProjectId = ForeignProject.Id;
	ForeignCable.FromFixture = ForeignA.Id;
	ForeignCable.ToFixture = ForeignB.Id;
	TestTrue(TEXT("cable voisin"), CableRepo.Create(ForeignCable));

	const FString BadPath = Directory / TEXT("rollback.snapshot.json");
	FString Json;
	TestTrue(TEXT("snapshot relu"), FFileHelper::LoadFileToString(Json, *Info.Path));
	TestTrue(TEXT("cable du snapshot present"), Json.Contains(Cable.Id));
	Json.ReplaceInline(*Cable.Id, *CollisionCableId);
	TestTrue(TEXT("snapshot de rollback ecrit"), FFileHelper::SaveStringToFile(Json, *BadPath,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));

	TestFalse(TEXT("restauration en echec refusee"),
		ScenoSnapshots::Restore(Database, ProjectId, BadPath, Error));
	TestTrue(TEXT("erreur de cable signalee"), Error.Contains(TEXT("cable")));

	// La scene courante doit etre exactement celle d'avant la tentative.
	TArray<FScenoFixture> RemainingFixtures;
	TestEqual(TEXT("deux fixtures conservees"),
		FixtureRepo.ListByProject(ProjectId, RemainingFixtures), 2);
	FScenoFixture Kept;
	TestTrue(TEXT("fixture deplacee toujours presente"), FixtureRepo.GetById(First.Id, Kept));
	TestTrue(TEXT("position courante conservee"),
		Kept.Location.Equals(FVector(700.0, 100.0, 0.0), 0.1));
	TestTrue(TEXT("fixture supplementaire conservee"), FixtureRepo.GetById(Extra.Id, Kept));
	TArray<FScenoFixture> ForeignFixtures;
	TestEqual(TEXT("fixtures du projet voisin intactes"),
		FixtureRepo.ListByProject(ForeignProject.Id, ForeignFixtures), 2);

	TArray<FScenoCable> RemainingCables;
	TestEqual(TEXT("deux cables conserves"),
		CableRepo.ListByProject(ProjectId, RemainingCables), 2);
	TArray<FScenoCable> ForeignCables;
	TestEqual(TEXT("cable voisin intact"),
		CableRepo.ListByProject(ForeignProject.Id, ForeignCables), 1);

	TArray<FScenoLayer> RemainingLayers = LayerRepo.ListByProject(ProjectId);
	TestEqual(TEXT("calque conserve"), RemainingLayers.Num(), 1);
	TestEqual(TEXT("identifiant du calque conserve"), RemainingLayers[0].Id, LayerId);
	TArray<FScenoCircuit> RemainingCircuits;
	TestEqual(TEXT("circuit conserve"),
		PowerRepo.ListByProject(ProjectId, RemainingCircuits), 1);
	TestEqual(TEXT("identifiant du circuit conserve"), RemainingCircuits[0].Id, Circuit.Id);

	FScenoProject KeptProject;
	TestTrue(TEXT("projet toujours lisible"), Projects.GetById(ProjectId, KeptProject));
	TestEqual(TEXT("nom courant conserve"), KeptProject.Name, FString(TEXT("Nom courant")));

	FString IntegrityError;
	TestTrue(TEXT("integrite apres rollback"), Database.RunIntegrityCheck(IntegrityError));

	Manager.CloseProject(Error);
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	IFileManager::Get().DeleteDirectory(*ScenoSnapshots::GetDirectory(ProjectId), false, true);
	return true;
}

#endif
