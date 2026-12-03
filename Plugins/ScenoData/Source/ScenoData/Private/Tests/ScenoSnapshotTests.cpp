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

#endif
