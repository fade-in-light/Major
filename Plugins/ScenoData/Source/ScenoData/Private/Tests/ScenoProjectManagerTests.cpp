// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Project/ScenoProjectLock.h"
#include "Project/ScenoProjectManager.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeProjectTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	void CleanupProjectTestDirectory(const FString& Directory)
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	void CreateType(FScenoFixtureRepo& Fixtures)
	{
		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.project.test");
		Type.Name = TEXT("Moving head de test");
		Type.Footprint = 16;
		Type.ModesJson = TEXT("[{\"name\":\"Basic\",\"footprint\":16}]");
		Fixtures.UpsertType(Type);
	}

	FScenoFixture MakeFixture(const FString& ProjectId, const FString& LayerId, int32 Index)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = ProjectId;
		Fixture.LayerId = LayerId;
		Fixture.TypeId = TEXT("type.project.test");
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1 + (Index / 512);
		Fixture.Address = 1 + (Index % 512);
		Fixture.Location = FVector(Index * 50.0, 100.0, 400.0);
		return Fixture;
	}

	/**
	 * Empreinte des lignes de fixtures : identite, calque, type, patch, position.
	 * Sert au critere d'acceptation « Save -> Close -> Open sans perte ».
	 */
	FString HashFixtures(FScenoFixtureRepo& Fixtures, const FString& ProjectId, int32& OutCount)
	{
		TArray<FScenoFixture> All;
		OutCount = Fixtures.ListByProject(ProjectId, All);
		All.Sort([](const FScenoFixture& A, const FScenoFixture& B) { return A.Id < B.Id; });

		FString Combined;
		for (const FScenoFixture& Fixture : All)
		{
			Combined += FString::Printf(TEXT("%s|%s|%s|%s|%d|%d|%.3f,%.3f,%.3f;"),
				*Fixture.Id, *Fixture.LayerId, *Fixture.TypeId, *Fixture.DmxMode,
				Fixture.Universe, Fixture.Address,
				Fixture.Location.X, Fixture.Location.Y, Fixture.Location.Z);
		}
		return FString::Printf(TEXT("%08x-%d"), FCrc::StrCrc32(*Combined), All.Num());
	}
}

// ---------------------------------------------------------------------------
// Sceno.Project.New — projet vierge : base, projet, calque "Scene", etat modifie.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProjectNewTest, "Sceno.Project.New",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoProjectNewTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeProjectTestDirectory(TEXT("ProjectNew"));
	const FString Database = Directory / TEXT("work.db");
	const FString RecentsIni = Directory / TEXT("recents.ini");

	FScenoProjectManager Manager(RecentsIni);
	FString Error;

	TestTrue(TEXT("nouveau projet cree"), Manager.NewProject(TEXT("Salle 1"), Database, Error));
	TestTrue(TEXT("projet ouvert"), Manager.IsOpen());
	TestEqual(TEXT("nom du projet"), Manager.GetProject().Name, FString(TEXT("Salle 1")));
	TestTrue(TEXT("base de travail notee"), Manager.GetContext().WorkingDatabasePath.Equals(Database));
	TestFalse(TEXT("aucune archive avant enregistrement"), Manager.HasArchive());
	TestTrue(TEXT("projet neuf marque modifie"), Manager.IsDirty());
	TestTrue(TEXT("etoile dans le titre"), Manager.GetWindowTitle().Contains(TEXT("*")));

	// Calque "Scene" cree avec le projet.
	FScenoLayerRepo Layers(Manager.GetDatabase());
	const TArray<FScenoLayer> Created = Layers.ListByProject(Manager.GetProject().Id);
	TestEqual(TEXT("un calque"), Created.Num(), 1);
	if (Created.Num() == 1)
	{
		TestEqual(TEXT("calque Scene"), Created[0].Name, FString(TEXT("Scene")));
	}

	// Enregistrer sans archive doit echouer explicitement, pas silencieusement.
	FString SaveError;
	TestFalse(TEXT("enregistrer sans archive echoue"), Manager.SaveProject(SaveError));
	TestTrue(TEXT("erreur expliquee"), SaveError.Contains(TEXT("Enregistrer sous")));
	TestTrue(TEXT("toujours modifie"), Manager.IsDirty());

	// Deuxieme projet sur la meme base : refuse.
	FString SecondError;
	TestFalse(TEXT("base existante refusee"), Manager.NewProject(TEXT("Doublon"), Database, SecondError));
	TestTrue(TEXT("refus explique"), SecondError.Contains(TEXT("existe deja")));

	Manager.CloseProject(Error);
	TestFalse(TEXT("projet ferme"), Manager.IsOpen());
	TestTrue(TEXT("titre neutre apres fermeture"), Manager.GetWindowTitle().Equals(TEXT("ScenoSuite")));

	CleanupProjectTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Project.RoundTrip — 50 fixtures : Save -> Close -> Open, memes lignes.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProjectRoundTripTest, "Sceno.Project.RoundTrip50",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoProjectRoundTripTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeProjectTestDirectory(TEXT("ProjectRoundTrip"));
	const FString RecentsIni = Directory / TEXT("recents.ini");

	FScenoProjectManager Manager(RecentsIni);
	FString Error;

	TestTrue(TEXT("projet cree"), Manager.NewProject(TEXT("Scene 50"), Directory / TEXT("work.db"), Error));

	FScenoFixtureRepo Fixtures(Manager.GetDatabase());
	CreateType(Fixtures);
	FScenoLayerRepo Layers(Manager.GetDatabase());
	const TArray<FScenoLayer> SceneLayers = Layers.ListByProject(Manager.GetProject().Id);
	TestEqual(TEXT("calque disponible"), SceneLayers.Num(), 1);
	if (SceneLayers.Num() != 1)
	{
		CleanupProjectTestDirectory(Directory);
		return false;
	}

	for (int32 Index = 0; Index < 50; ++Index)
	{
		FScenoFixture Fixture = MakeFixture(Manager.GetProject().Id, SceneLayers[0].Id, Index);
		if (!Fixtures.Insert(Fixture))
		{
			AddError(FString::Printf(TEXT("insertion de la fixture %d impossible"), Index));
			CleanupProjectTestDirectory(Directory);
			return false;
		}
	}

	int32 CountBefore = 0;
	const FString HashBefore = HashFixtures(Fixtures, Manager.GetProject().Id, CountBefore);
	TestEqual(TEXT("50 fixtures ecrites"), CountBefore, 50);

	const FString Archive = Directory / TEXT("scene.sceno");
	TestTrue(TEXT("enregistrement sous"), Manager.SaveProjectAs(Archive, Error));
	TestTrue(TEXT("archive presente"), IFileManager::Get().FileExists(*Archive));
	TestFalse(TEXT("plus modifie apres enregistrement"), Manager.IsDirty());
	TestTrue(TEXT("chemin d'archive retenu"), Manager.HasArchive());
	TestEqual(TEXT("recent ajoute"), Manager.GetRecents().Get().Num(), 1);

	Manager.CloseProject(Error);
	TestFalse(TEXT("projet ferme"), Manager.IsOpen());

	// Reouverture sur une base de travail differente : l'archive est un instantane.
	FScenoProjectManager Reopened(RecentsIni);
	TestTrue(TEXT("archive reouverte"),
		Reopened.OpenProject(Archive, Directory / TEXT("reopen.db"), Directory / TEXT("assets"), Error));
	TestEqual(TEXT("nom conserve"), Reopened.GetProject().Name, FString(TEXT("Scene 50")));
	TestFalse(TEXT("reouverture non modifiee"), Reopened.IsDirty());

	FScenoFixtureRepo Reloaded(Reopened.GetDatabase());
	int32 CountAfter = 0;
	const FString HashAfter = HashFixtures(Reloaded, Reopened.GetProject().Id, CountAfter);

	TestEqual(TEXT("50 fixtures relues"), CountAfter, 50);
	TestEqual(TEXT("empreinte des lignes identique"), HashAfter, HashBefore);
	AddInfo(FString::Printf(TEXT("empreinte avant=%s apres=%s"), *HashBefore, *HashAfter));

	Reopened.CloseProject(Error);
	CleanupProjectTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Project.WriteFailure — echec d'ecriture signale, etat inchange.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProjectWriteFailureTest, "Sceno.Project.WriteFailure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoProjectWriteFailureTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeProjectTestDirectory(TEXT("ProjectWrite"));
	const FString RecentsIni = Directory / TEXT("recents.ini");

	FScenoProjectManager Manager(RecentsIni);
	FString Error;
	TestTrue(TEXT("projet cree"), Manager.NewProject(TEXT("Ecriture"), Directory / TEXT("work.db"), Error));

	// Dossier cible absent : ni creation implicite, ni succes trompeur.
	const FString Impossible = Directory / TEXT("absent") / TEXT("projet.sceno");
	FString WriteError;
	TestFalse(TEXT("enregistrement dans un dossier absent echoue"),
		Manager.SaveProjectAs(Impossible, WriteError));
	TestTrue(TEXT("erreur d'ecriture expliquee"), WriteError.Contains(TEXT("inexistant")));
	TestFalse(TEXT("aucune archive retenue"), Manager.HasArchive());
	TestTrue(TEXT("projet toujours modifie"), Manager.IsDirty());
	TestFalse(TEXT("rien ecrit sur le disque"), IFileManager::Get().FileExists(*Impossible));

	Manager.CloseProject(Error);
	CleanupProjectTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Project.Recents — plafond, ordre, deduplication, purge des disparus.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProjectRecentsTest, "Sceno.Project.Recents",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoProjectRecentsTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeProjectTestDirectory(TEXT("ProjectRecents"));
	const FString RecentsIni = Directory / TEXT("recents.ini");

	FScenoRecentProjects Recents(RecentsIni);
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Recents.Add(Directory / FString::Printf(TEXT("projet%d.sceno"), Index));
	}

	TestEqual(TEXT("liste plafonnee"), Recents.Get().Num(), FScenoRecentProjects::MaxEntries());
	if (Recents.Get().IsValidIndex(0))
	{
		TestTrue(TEXT("le plus recent en tete"), Recents.Get()[0].EndsWith(TEXT("projet9.sceno")));
	}

	// Deduplication insensible a la casse (Windows).
	Recents.Add((Directory / TEXT("PROJET5.sceno")).ToUpper());
	TestEqual(TEXT("pas de doublon"), Recents.Get().Num(), FScenoRecentProjects::MaxEntries());
	if (Recents.Get().IsValidIndex(0))
	{
		TestTrue(TEXT("entree remontee en tete"), Recents.Get()[0].EndsWith(TEXT("PROJET5.SCENO")));
	}

	// Persistance : une seconde instance relit le meme fichier.
	FScenoRecentProjects Reloaded(RecentsIni);
	Reloaded.Load();
	TestEqual(TEXT("recents persistes"), Reloaded.Get().Num(), Recents.Get().Num());
	if (Reloaded.Get().IsValidIndex(0) && Recents.Get().IsValidIndex(0))
	{
		TestTrue(TEXT("meme tete apres relecture"), Reloaded.Get()[0].Equals(Recents.Get()[0], ESearchCase::IgnoreCase));
	}
	else
	{
		AddError(TEXT("les recents relus sont vides : persistance perdue"));
	}

	// Purge : seuls les fichiers reellement presents restent.
	FScenoRecentProjects Purged(Directory / TEXT("purge.ini"));
	const FString Existing = Directory / TEXT("existant.sceno");
	FFileHelper::SaveStringToFile(TEXT("x"), *Existing);
	Purged.Add(Existing);
	Purged.Add(Directory / TEXT("disparu.sceno"));
	TestEqual(TEXT("purge retire le disparu"), Purged.PruneMissing(), 1);
	TestEqual(TEXT("un seul recent restant"), Purged.Get().Num(), 1);

	CleanupProjectTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Project.OpenInvalid — archive invalide et index de recent hors liste.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProjectOpenInvalidTest, "Sceno.Project.OpenInvalid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoProjectOpenInvalidTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeProjectTestDirectory(TEXT("ProjectInvalid"));
	const FString RecentsIni = Directory / TEXT("recents.ini");

	const FString NotAnArchive = Directory / TEXT("faux.sceno");
	FFileHelper::SaveStringToFile(TEXT("ceci n'est pas une archive"), *NotAnArchive);

	FScenoProjectManager Manager(RecentsIni);
	FString Error;
	TestFalse(TEXT("fichier non archive refuse"),
		Manager.OpenProject(NotAnArchive, Directory / TEXT("work.db"), Directory / TEXT("assets"), Error));
	TestTrue(TEXT("refus explique"), Error.Contains(TEXT("archive")));
	TestFalse(TEXT("aucun projet ouvert apres echec"), Manager.IsOpen());

	FString RecentError;
	TestFalse(TEXT("recent hors liste refuse"),
		Manager.OpenRecent(3, Directory / TEXT("work2.db"), Directory / TEXT("assets"), RecentError));
	TestTrue(TEXT("refus explique (recent)"), RecentError.Contains(TEXT("recent")));

	CleanupProjectTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Project.Lock — verrou consultatif : refus d'un second detenteur, reprise d'un orphelin.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProjectLockTest, "Sceno.Project.Lock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoProjectLockTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeProjectTestDirectory(TEXT("ProjectLock"));
	const FString Archive = Directory / TEXT("verrou.sceno");
	const FString LockPath = FScenoProjectLock::LockPathFor(Archive);

	FScenoProjectLock First;
	FString Error;
	TestTrue(TEXT("premier verrou pris"), First.Acquire(Archive, Error));
	TestTrue(TEXT("fichier de verrou ecrit"), IFileManager::Get().FileExists(*LockPath));
	TestTrue(TEXT("verrou decrit"), FScenoProjectLock::Describe(Archive).Contains(TEXT("session=")));

	// Meme processus, autre session : deux fenetres sur la meme archive.
	FScenoProjectLock Second;
	FString Conflict;
	TestFalse(TEXT("second detenteur refuse"), Second.Acquire(Archive, Conflict));
	TestTrue(TEXT("refus explique"), Conflict.Contains(TEXT("verrouillee")));

	First.Release();
	TestFalse(TEXT("fichier de verrou supprime"), IFileManager::Get().FileExists(*LockPath));
	TestTrue(TEXT("second detenteur accepte apres relache"), Second.Acquire(Archive, Conflict));
	Second.Release();

	// Orphelin : pid disparu et horodatage ancien.
	const int64 OldTime = FDateTime::UtcNow().ToUnixTimestamp() - (FScenoProjectLock::StaleAfterSeconds() + 60);
	FFileHelper::SaveStringToFile(
		FString::Printf(TEXT("pid=999999\nsession=disparue\ntime=%lld\n"), OldTime), *LockPath);

	FScenoProjectLock Third;
	FString Taken;
	TestTrue(TEXT("verrou orphelin repris"), Third.Acquire(Archive, Taken));
	Third.Release();

	CleanupProjectTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Project.LockIntegration — deux gestionnaires ne peuvent pas ouvrir la meme archive.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoProjectLockIntegrationTest, "Sceno.Project.LockIntegration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoProjectLockIntegrationTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeProjectTestDirectory(TEXT("ProjectLockIntegration"));
	const FString Archive = Directory / TEXT("partage.sceno");
	const FString RecentsIni = Directory / TEXT("recents.ini");

	// Session A : cree puis enregistre l'archive, verrou relache a la fermeture.
	{
		FScenoProjectManager Creator(RecentsIni);
		FString Error;
		TestTrue(TEXT("projet cree"), Creator.NewProject(TEXT("Partage"), Directory / TEXT("a.db"), Error));
		TestTrue(TEXT("archive enregistree"), Creator.SaveProjectAs(Archive, Error));
		Creator.CloseProject(Error);
	}

	// Session A garde l'archive ouverte ; session B doit echouer.
	FScenoProjectManager SessionA(RecentsIni);
	FString Error;
	TestTrue(TEXT("session A ouvre"),
		SessionA.OpenProject(Archive, Directory / TEXT("a2.db"), Directory / TEXT("assetsA"), Error));

	FScenoProjectManager SessionB(RecentsIni);
	FString OpenError;
	TestFalse(TEXT("session B refusee"),
		SessionB.OpenProject(Archive, Directory / TEXT("b.db"), Directory / TEXT("assetsB"), OpenError));
	TestTrue(TEXT("refus explique"), OpenError.Contains(TEXT("verrouillee")));

	// Ecraser l'archive d'une autre session est aussi refuse.
	TestTrue(TEXT("session B a son propre projet"),
		SessionB.NewProject(TEXT("Autre"), Directory / TEXT("b2.db"), OpenError));
	FString SaveError;
	TestFalse(TEXT("ecrasement refuse"), SessionB.SaveProjectAs(Archive, SaveError));
	TestTrue(TEXT("ecrasement explique"), SaveError.Contains(TEXT("verrouillee")));

	// A ferme : B peut ouvrir.
	SessionA.CloseProject(Error);
	TestTrue(TEXT("session B acceptee apres fermeture de A"),
		SessionB.OpenProject(Archive, Directory / TEXT("b3.db"), Directory / TEXT("assetsB"), OpenError));

	SessionB.CloseProject(Error);
	CleanupProjectTestDirectory(Directory);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
