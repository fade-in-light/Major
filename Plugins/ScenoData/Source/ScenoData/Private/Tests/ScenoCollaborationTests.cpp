// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Collab/ScenoCollaboration.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Project/ScenoProjectManager.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"

namespace
{
	FString MakeCollabTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
			FString::Printf(TEXT("Collab-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	/**
	 * Cree le projet, son calque, un type et une fixture.
	 *
	 * @return false si la preparation echoue : l'appelant a deja signale l'erreur.
	 */
	bool PrepareCollabScene(FScenoProjectManager& Manager, FString& OutProjectId, FString& OutLayerId,
		FString& OutFixtureId)
	{
		FScenoDatabase& Database = Manager.GetDatabase();
		OutProjectId = Manager.GetProject().Id;

		FScenoLayerRepo Layers(Database);
		const TArray<FScenoLayer> Existing = Layers.ListByProject(OutProjectId);
		if (Existing.Num() == 0)
		{
			return false;
		}
		OutLayerId = Existing[0].Id;

		FScenoFixtureRepo Fixtures(Database);
		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.collab.test");
		Type.Name = TEXT("Fixture collaboration");
		Type.Manufacturer = TEXT("Sceno");
		Type.Footprint = 16;
		if (!Fixtures.UpsertType(Type))
		{
			return false;
		}

		FScenoFixture Fixture;
		Fixture.ProjectId = OutProjectId;
		Fixture.LayerId = OutLayerId;
		Fixture.TypeId = Type.Id;
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1;
		Fixture.Address = 1;
		Fixture.Location = FVector(100.0, 100.0, 0.0);
		if (!Fixtures.Insert(Fixture))
		{
			return false;
		}
		OutFixtureId = Fixture.Id;
		return true;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Collab.PresenceLocks — deux pairs, verrous consultatifs et sorties.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCollabPresenceLocksTest, "Sceno.Collab.PresenceLocks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoCollabPresenceLocksTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeCollabTestDirectory();
	const FString DatabasePath = Directory / TEXT("collab.db");
	const FString RecentsIni = Directory / TEXT("recents.ini");

	FScenoProjectManager Manager(RecentsIni);
	FString Error;
	if (!TestTrue(TEXT("projet cree"), Manager.NewProject(TEXT("Projet collaboration"), DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}
	FScenoDatabase& Database = Manager.GetDatabase();

	FString ProjectId;
	FString LayerId;
	FString FixtureId;
	if (!TestTrue(TEXT("scene preparee"), PrepareCollabScene(Manager, ProjectId, LayerId, FixtureId)))
	{
		Manager.CloseProject(Error);
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	// --- Presence ---------------------------------------------------------
	FScenoPeer Alice;
	FScenoPeer Bob;
	TestTrue(TEXT("Alice rejoint"), ScenoCollaboration::JoinPeer(Database, ProjectId,
		TEXT("Alice"), Alice, Error));
	TestTrue(TEXT("Bob rejoint"), ScenoCollaboration::JoinPeer(Database, ProjectId,
		TEXT("Bob"), Bob, Error));
	TestFalse(TEXT("identifiants distincts"), Alice.Id == Bob.Id);

	TArray<FScenoPeer> Peers;
	TestEqual(TEXT("deux pairs actifs"),
		ScenoCollaboration::ListActivePeers(Database, ProjectId, Peers), 2);

	// Rejoindre sous le meme nom reutilise la ligne : pas de doublon fantome.
	FScenoPeer AliceAgain;
	TestTrue(TEXT("Alice rejoint a nouveau"), ScenoCollaboration::JoinPeer(Database, ProjectId,
		TEXT("Alice"), AliceAgain, Error));
	TestEqual(TEXT("meme pair reutilise"), AliceAgain.Id, Alice.Id);
	Peers.Reset();
	TestEqual(TEXT("toujours deux pairs"),
		ScenoCollaboration::ListActivePeers(Database, ProjectId, Peers), 2);

	// Un projet absent de la base ne peut pas accueillir de pair.
	FScenoPeer Ghost;
	TestFalse(TEXT("projet inconnu refuse"), ScenoCollaboration::JoinPeer(Database,
		TEXT("projet.absent"), TEXT("Ghost"), Ghost, Error));

	// --- Verrou -----------------------------------------------------------
	FScenoEntityLock Lock;
	TestTrue(TEXT("verrou pris par Alice"), ScenoCollaboration::AcquireLock(Database, ProjectId,
		TEXT("fixture"), FixtureId, Alice.Id, 60, Lock, Error) == EScenoCollabResult::Ok);
	TestEqual(TEXT("detenteur du verrou"), Lock.OwnerId, Alice.Id);

	// Alice renouvelle son propre verrou sans conflit.
	FScenoEntityLock Renewed;
	TestTrue(TEXT("verrou renouvele"), ScenoCollaboration::AcquireLock(Database, ProjectId,
		TEXT("fixture"), FixtureId, Alice.Id, 120, Renewed, Error) == EScenoCollabResult::Ok);
	TestTrue(TEXT("bail prolonge"), Renewed.ExpiresAt > Lock.ExpiresAt);

	FScenoEntityLock Refused;
	TestTrue(TEXT("verrou refuse a Bob"), ScenoCollaboration::AcquireLock(Database, ProjectId,
		TEXT("fixture"), FixtureId, Bob.Id, 60, Refused, Error) == EScenoCollabResult::Locked);
	TestEqual(TEXT("detenteur signale"), Refused.OwnerId, Alice.Id);

	// Un verrou d'autrui bloque aussi la journalisation.
	FScenoChange Blocked;
	TestTrue(TEXT("modification refusee sous verrou"), ScenoCollaboration::RecordChange(Database,
		ProjectId, Bob.Id, TEXT("fixture"), FixtureId, TEXT("move"), 0, FString(), Blocked, Error)
		== EScenoCollabResult::Locked);

	// Seul le detenteur libere.
	TestTrue(TEXT("liberation refusee a Bob"), ScenoCollaboration::ReleaseLock(Database,
		TEXT("fixture"), FixtureId, Bob.Id, Error) == EScenoCollabResult::Denied);
	TestTrue(TEXT("liberation par Alice"), ScenoCollaboration::ReleaseLock(Database,
		TEXT("fixture"), FixtureId, Alice.Id, Error) == EScenoCollabResult::Ok);

	// --- Bail echu --------------------------------------------------------
	FScenoEntityLock BobLock;
	TestTrue(TEXT("verrou pris par Bob"), ScenoCollaboration::AcquireLock(Database, ProjectId,
		TEXT("fixture"), FixtureId, Bob.Id, 30, BobLock, Error) == EScenoCollabResult::Ok);

	TArray<FScenoEntityLock> Released;
	TestEqual(TEXT("verrou expire libere"),
		ScenoCollaboration::ReleaseExpiredLocks(Database, BobLock.ExpiresAt + 1, Released), 1);
	TestEqual(TEXT("plus aucun verrou"), Released.Num(), 1);

	TArray<FScenoEntityLock> Locks;
	TestEqual(TEXT("aucun verrou restant"),
		ScenoCollaboration::ListLocks(Database, ProjectId, Locks), 0);

	FScenoEntityLock TakenOver;
	TestTrue(TEXT("verrou repris apres expiration"), ScenoCollaboration::AcquireLock(Database,
		ProjectId, TEXT("fixture"), FixtureId, Alice.Id, 60, TakenOver, Error)
		== EScenoCollabResult::Ok);

	// --- Sortie -----------------------------------------------------------
	TestTrue(TEXT("Alice quitte"), ScenoCollaboration::LeavePeer(Database, Alice.Id, Error));
	Locks.Reset();
	TestEqual(TEXT("verrous d'Alice liberes"),
		ScenoCollaboration::ListLocks(Database, ProjectId, Locks), 0);
	Peers.Reset();
	TestEqual(TEXT("un seul pair restant"),
		ScenoCollaboration::ListActivePeers(Database, ProjectId, Peers), 1);

	// --- Presence perimee -------------------------------------------------
	const int64 Stale = FDateTime::UtcNow().ToUnixTimestamp()
		+ ScenoCollaboration::PresenceTimeoutSeconds + 5;
	Peers.Reset();
	TestEqual(TEXT("presence perimee ignoree"),
		ScenoCollaboration::ListActivePeers(Database, ProjectId, Peers, Stale), 0);
	TestEqual(TEXT("presence perimee purgee"),
		ScenoCollaboration::PrunePeers(Database, ProjectId, Stale), 1);
	Peers.Reset();
	TestEqual(TEXT("plus aucun pair"),
		ScenoCollaboration::ListActivePeers(Database, ProjectId, Peers), 0);

	Manager.CloseProject(Error);
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Collab.Changes — propagation d'un deplacement et conflit de revision.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCollabChangesTest, "Sceno.Collab.Changes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoCollabChangesTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeCollabTestDirectory();
	const FString DatabasePath = Directory / TEXT("collab.db");
	const FString RecentsIni = Directory / TEXT("recents.ini");

	FScenoProjectManager Manager(RecentsIni);
	FString Error;
	if (!TestTrue(TEXT("projet cree"), Manager.NewProject(TEXT("Projet collaboration"), DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}
	FScenoDatabase& Database = Manager.GetDatabase();

	FString ProjectId;
	FString LayerId;
	FString FixtureId;
	if (!TestTrue(TEXT("scene preparee"), PrepareCollabScene(Manager, ProjectId, LayerId, FixtureId)))
	{
		Manager.CloseProject(Error);
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture Initial;
	if (!TestTrue(TEXT("fixture relue"), Fixtures.GetById(FixtureId, Initial)))
	{
		Manager.CloseProject(Error);
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoPeer Alice;
	FScenoPeer Bob;
	TestTrue(TEXT("Alice rejoint"), ScenoCollaboration::JoinPeer(Database, ProjectId,
		TEXT("Alice"), Alice, Error));
	TestTrue(TEXT("Bob rejoint"), ScenoCollaboration::JoinPeer(Database, ProjectId,
		TEXT("Bob"), Bob, Error));

	// --- Modification acceptee puis appliquee -----------------------------
	FString MovePayload;
	TestTrue(TEXT("charge utile construite"), ScenoCollaboration::MakeFixtureMovePayload(
		FVector(250.0, 150.0, 20.0), FRotator(0.0, 90.0, 0.0), MovePayload));

	FScenoChange Accepted;
	TestTrue(TEXT("modification acceptee"), ScenoCollaboration::RecordChange(Database, ProjectId,
		Alice.Id, TEXT("fixture"), FixtureId, TEXT("move"), Initial.Revision, MovePayload,
		Accepted, Error) == EScenoCollabResult::Ok);
	TestTrue(TEXT("entree au journal"), Accepted.Seq > 0);
	TestTrue(TEXT("en attente d'application"), Accepted.State == EScenoChangeState::Pending);

	TestTrue(TEXT("modification appliquee"), ScenoCollaboration::ApplyChange(Database, Accepted,
		Error) == EScenoCollabResult::Ok);
	TestTrue(TEXT("etat applique"), Accepted.State == EScenoChangeState::Applied);

	FScenoFixture Moved;
	TestTrue(TEXT("fixture relue apres application"), Fixtures.GetById(FixtureId, Moved));
	TestEqual(TEXT("position propagee"), Moved.Location.X, 250.0);
	TestEqual(TEXT("hauteur propagee"), Moved.Location.Z, 20.0);
	TestEqual(TEXT("rotation propagee"), Moved.Rotation.Yaw, 90.0);
	TestEqual(TEXT("revision incrementee"), Moved.Revision, Initial.Revision + 1);

	TArray<FScenoChange> Journal;
	TestEqual(TEXT("journal d'une entree"), ScenoCollaboration::ListChanges(Database, ProjectId,
		0, Journal), 1);
	Journal.Reset();
	TestEqual(TEXT("journal incremental vide"), ScenoCollaboration::ListChanges(Database,
		ProjectId, Accepted.Seq, Journal), 0);

	// --- La base avance localement ----------------------------------------
	FScenoFixture Local = Moved;
	Local.Location = FVector(-100.0, 0.0, 0.0);
	TestTrue(TEXT("deplacement local"), Fixtures.Update(Local));
	FScenoFixture AfterLocal;
	TestTrue(TEXT("fixture relue apres ecriture locale"),
		Fixtures.GetById(FixtureId, AfterLocal));
	const int32 LocalRevision = AfterLocal.Revision;
	TestTrue(TEXT("revision locale avancee"), LocalRevision > Moved.Revision);

	// --- Modification fondee sur l'ancienne revision : conflit -------------
	FString StalePayload;
	TestTrue(TEXT("charge utile perimee construite"), ScenoCollaboration::MakeFixtureMovePayload(
		FVector(999.0, 999.0, 0.0), FRotator::ZeroRotator, StalePayload));

	FScenoChange Stale;
	TestTrue(TEXT("conflit detecte"), ScenoCollaboration::RecordChange(Database, ProjectId,
		Alice.Id, TEXT("fixture"), FixtureId, TEXT("move"), Moved.Revision, StalePayload,
		Stale, Error) == EScenoCollabResult::Conflict);
	TestTrue(TEXT("etat conflit"), Stale.State == EScenoChangeState::Conflict);
	TestTrue(TEXT("application refusee"), ScenoCollaboration::ApplyChange(Database, Stale, Error)
		== EScenoCollabResult::Conflict);

	FScenoFixture AfterStale;
	TestTrue(TEXT("fixture relue apres conflit"), Fixtures.GetById(FixtureId, AfterStale));
	TestEqual(TEXT("scene intacte"), AfterStale.Location.X, -100.0);
	TestEqual(TEXT("revision inchangee"), AfterStale.Revision, LocalRevision);

	// --- Conflit liste puis resolu ----------------------------------------
	TArray<FScenoConflict> Conflicts;
	TestEqual(TEXT("un conflit ouvert"), ScenoCollaboration::ListConflicts(Database, ProjectId,
		Conflicts, false), 1);
	TestEqual(TEXT("revision de base"), Conflicts[0].BaseRevision, Moved.Revision);
	TestEqual(TEXT("revision courante"), Conflicts[0].CurrentRevision, LocalRevision);
	TestFalse(TEXT("conflit non resolu"), Conflicts[0].IsResolved());

	TestTrue(TEXT("conflit resolu"), ScenoCollaboration::ResolveConflict(Database,
		Conflicts[0].Seq, TEXT("garder la version locale"), Error));
	Conflicts.Reset();
	TestEqual(TEXT("plus de conflit ouvert"), ScenoCollaboration::ListConflicts(Database,
		ProjectId, Conflicts, false), 0);
	Conflicts.Reset();
	TestEqual(TEXT("conflit conserve dans l'historique"), ScenoCollaboration::ListConflicts(
		Database, ProjectId, Conflicts, true), 1);
	TestTrue(TEXT("resolution enregistree"), Conflicts[0].IsResolved());

	// --- Nouvelle base : la modification passe ----------------------------
	FString BobPayload;
	TestTrue(TEXT("charge utile courante construite"), ScenoCollaboration::MakeFixtureMovePayload(
		FVector(400.0, 0.0, 0.0), FRotator::ZeroRotator, BobPayload));

	FScenoChange BobChange;
	TestTrue(TEXT("modification de Bob acceptee"), ScenoCollaboration::RecordChange(Database,
		ProjectId, Bob.Id, TEXT("fixture"), FixtureId, TEXT("move"), LocalRevision, BobPayload,
		BobChange, Error) == EScenoCollabResult::Ok);
	TestTrue(TEXT("modification de Bob appliquee"), ScenoCollaboration::ApplyChange(Database,
		BobChange, Error) == EScenoCollabResult::Ok);

	FScenoFixture Final;
	TestTrue(TEXT("fixture relue apres fusion"), Fixtures.GetById(FixtureId, Final));
	TestEqual(TEXT("position finale"), Final.Location.X, 400.0);
	TestEqual(TEXT("revision finale"), Final.Revision, LocalRevision + 1);

	Journal.Reset();
	TestEqual(TEXT("journal complet"), ScenoCollaboration::ListChanges(Database, ProjectId,
		0, Journal), 3);

	// --- Entrees invalides -------------------------------------------------
	FScenoChange Unknown;
	TestTrue(TEXT("type d'entite refuse"), ScenoCollaboration::RecordChange(Database, ProjectId,
		Alice.Id, TEXT("spaceship"), FixtureId, TEXT("move"), 0, FString(), Unknown, Error)
		== EScenoCollabResult::Error);
	TestTrue(TEXT("pair inconnu refuse"), ScenoCollaboration::RecordChange(Database, ProjectId,
		TEXT("pair.absent"), TEXT("fixture"), FixtureId, TEXT("move"), 0, FString(), Unknown, Error)
		== EScenoCollabResult::Error);

	Manager.CloseProject(Error);
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
