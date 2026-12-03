// Copyright Epic Games, Inc. All Rights Reserved.

#include "Collab/ScenoCollaboration.h"

#include "Db/ScenoDatabase.h"
#include "Db/ScenoTransaction.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Repo/ScenoProjectRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	const TCHAR* PayloadFormatName = TEXT("sceno.collab.fixture");

	const TCHAR* PeerColors[] =
	{
		TEXT("#4FA3E3"), TEXT("#E3A04F"), TEXT("#7FD18A"), TEXT("#D97AC8"), TEXT("#E36A6A")
	};

	int64 NowUnix()
	{
		return FDateTime::UtcNow().ToUnixTimestamp();
	}

	double ReadDouble(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double Default)
	{
		double Value = Default;
		Object->TryGetNumberField(Field, Value);
		return Value;
	}

	bool ValidatePeer(FScenoCollaborationRepo& Repo, const FString& ProjectId,
		const FString& PeerId, FString& OutError)
	{
		FScenoPeer Peer;
		if (!Repo.GetPeer(PeerId, Peer))
		{
			OutError = TEXT("pair inconnu : rejoignez la scene avant d'editer");
			return false;
		}
		if (Peer.ProjectId != ProjectId)
		{
			OutError = TEXT("ce pair travaille sur un autre projet");
			return false;
		}
		return true;
	}
}

const TCHAR* ScenoCollaboration::PayloadFormat()
{
	return PayloadFormatName;
}

bool ScenoCollaboration::IsSupportedEntityKind(const FString& EntityKind)
{
	return EntityKind == TEXT("fixture") || EntityKind == TEXT("layer")
		|| EntityKind == TEXT("cable") || EntityKind == TEXT("circuit")
		|| EntityKind == TEXT("type");
}

// ---------------------------------------------------------------------------
// Presence
// ---------------------------------------------------------------------------

bool ScenoCollaboration::JoinPeer(FScenoDatabase& Database, const FString& ProjectId,
	const FString& DisplayName, FScenoPeer& OutPeer, FString& OutError)
{
	OutError.Empty();
	OutPeer = FScenoPeer();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		OutError = TEXT("base ou projet indisponible");
		return false;
	}

	FScenoProjectRepo Projects(Database);
	if (!Projects.Exists(ProjectId))
	{
		OutError = TEXT("projet introuvable dans cette base");
		return false;
	}

	const FString Name = DisplayName.TrimStartAndEnd().IsEmpty()
		? TEXT("Utilisateur") : DisplayName.TrimStartAndEnd();
	const int64 Now = NowUnix();

	FScenoCollaborationRepo Repo(Database);
	TArray<FScenoPeer> Active;
	Repo.ListPeers(ProjectId, Now - PresenceTimeoutSeconds, Active);
	for (const FScenoPeer& Existing : Active)
	{
		if (Existing.DisplayName == Name)
		{
			Repo.TouchPeer(Existing.Id, Now);
			OutPeer = Existing;
			OutPeer.LastSeen = Now;
			return true;
		}
	}

	FScenoPeer Peer;
	Peer.ProjectId = ProjectId;
	Peer.DisplayName = Name;
	Peer.SessionId = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens);
	Peer.Color = PeerColors[Active.Num() % UE_ARRAY_COUNT(PeerColors)];
	Peer.JoinedAt = Now;
	Peer.LastSeen = Now;
	if (!Repo.InsertPeer(Peer))
	{
		OutError = TEXT("enregistrement de la presence impossible");
		return false;
	}

	OutPeer = Peer;
	return true;
}

bool ScenoCollaboration::RefreshPeer(FScenoDatabase& Database, const FString& PeerId,
	FString& OutError)
{
	OutError.Empty();
	if (!Database.IsOpen() || PeerId.IsEmpty())
	{
		OutError = TEXT("base ou pair indisponible");
		return false;
	}

	FScenoCollaborationRepo Repo(Database);
	FScenoPeer Peer;
	if (!Repo.GetPeer(PeerId, Peer))
	{
		OutError = TEXT("pair inconnu");
		return false;
	}
	if (!Repo.TouchPeer(PeerId, NowUnix()))
	{
		OutError = TEXT("battement de presence non enregistre");
		return false;
	}
	return true;
}

bool ScenoCollaboration::LeavePeer(FScenoDatabase& Database, const FString& PeerId,
	FString& OutError)
{
	OutError.Empty();
	if (!Database.IsOpen() || PeerId.IsEmpty())
	{
		OutError = TEXT("base ou pair indisponible");
		return false;
	}

	FScenoCollaborationRepo Repo(Database);
	FScenoPeer Peer;
	if (!Repo.GetPeer(PeerId, Peer))
	{
		OutError = TEXT("pair inconnu");
		return false;
	}

	FScenoTransaction Transaction(Database);
	if (!Transaction.IsActive())
	{
		OutError = TEXT("transaction de sortie impossible");
		return false;
	}

	TArray<FScenoEntityLock> Locks;
	Repo.ListLocks(Peer.ProjectId, Locks);
	for (const FScenoEntityLock& Lock : Locks)
	{
		if (Lock.OwnerId == PeerId
			&& !Repo.DeleteLock(Lock.EntityKind, Lock.EntityId, PeerId))
		{
			Transaction.Rollback();
			OutError = TEXT("liberation des verrous impossible");
			return false;
		}
	}

	if (!Repo.DeletePeer(PeerId))
	{
		Transaction.Rollback();
		OutError = TEXT("suppression de la presence impossible");
		return false;
	}

	if (!Transaction.Commit())
	{
		OutError = Transaction.GetError().IsEmpty()
			? TEXT("sortie de scene non validee") : Transaction.GetError();
		return false;
	}
	return true;
}

int32 ScenoCollaboration::ListActivePeers(FScenoDatabase& Database, const FString& ProjectId,
	TArray<FScenoPeer>& OutPeers, int64 NowUnixOverride)
{
	OutPeers.Reset();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		return 0;
	}

	const int64 Now = NowUnixOverride > 0 ? NowUnixOverride : NowUnix();
	FScenoCollaborationRepo Repo(Database);
	return Repo.ListPeers(ProjectId, Now - PresenceTimeoutSeconds, OutPeers);
}

int32 ScenoCollaboration::PrunePeers(FScenoDatabase& Database, const FString& ProjectId,
	int64 NowUnixOverride)
{
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		return 0;
	}

	const int64 Now = NowUnixOverride > 0 ? NowUnixOverride : NowUnix();
	FScenoCollaborationRepo Repo(Database);

	TArray<FString> RemovedIds;
	Repo.DeletePeersBefore(ProjectId, Now - PresenceTimeoutSeconds, RemovedIds);
	if (RemovedIds.Num() == 0)
	{
		return 0;
	}

	// Un pair purge ne doit pas laisser de verrou derriere lui.
	TArray<FScenoEntityLock> Locks;
	Repo.ListLocks(ProjectId, Locks);
	for (const FScenoEntityLock& Lock : Locks)
	{
		if (RemovedIds.Contains(Lock.OwnerId))
		{
			Repo.DeleteLock(Lock.EntityKind, Lock.EntityId, Lock.OwnerId);
		}
	}
	return RemovedIds.Num();
}

// ---------------------------------------------------------------------------
// Verrous
// ---------------------------------------------------------------------------

EScenoCollabResult ScenoCollaboration::AcquireLock(FScenoDatabase& Database,
	const FString& ProjectId, const FString& EntityKind, const FString& EntityId,
	const FString& PeerId, int32 LeaseSeconds, FScenoEntityLock& OutLock, FString& OutError)
{
	OutError.Empty();
	OutLock = FScenoEntityLock();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		OutError = TEXT("base ou projet indisponible");
		return EScenoCollabResult::Error;
	}
	if (!IsSupportedEntityKind(EntityKind))
	{
		OutError = FString::Printf(TEXT("type d'entite non pris en charge : %s"), *EntityKind);
		return EScenoCollabResult::Error;
	}
	if (EntityId.IsEmpty())
	{
		OutError = TEXT("entite vide");
		return EScenoCollabResult::Error;
	}

	FScenoCollaborationRepo Repo(Database);
	if (!ValidatePeer(Repo, ProjectId, PeerId, OutError))
	{
		return EScenoCollabResult::Error;
	}

	const int64 Now = NowUnix();
	const int64 Expires = Now + (LeaseSeconds > 0 ? LeaseSeconds : DefaultLockLeaseSeconds);

	FScenoEntityLock Existing;
	if (Repo.GetLock(EntityKind, EntityId, Existing))
	{
		if (Existing.OwnerId == PeerId)
		{
			Repo.UpdateLockExpiry(EntityKind, EntityId, PeerId, Expires);
			OutLock = Existing;
			OutLock.ExpiresAt = Expires;
			return EScenoCollabResult::Ok;
		}
		if (Existing.ExpiresAt > 0 && Existing.ExpiresAt <= Now)
		{
			// Bail echu : le verrou est repris sans negociation.
			Repo.DeleteLock(EntityKind, EntityId, Existing.OwnerId);
		}
		else
		{
			OutLock = Existing;
			OutError = FString::Printf(TEXT("%s %s est verrouille par le pair %s"),
				*EntityKind, *EntityId, *Existing.OwnerId);
			return EScenoCollabResult::Locked;
		}
	}

	FScenoEntityLock Lock;
	Lock.EntityKind = EntityKind;
	Lock.EntityId = EntityId;
	Lock.ProjectId = ProjectId;
	Lock.OwnerId = PeerId;
	Lock.AcquiredAt = Now;
	Lock.ExpiresAt = Expires;
	if (!Repo.InsertLock(Lock))
	{
		// Course entre deux postes : la contrainte de cle primaire designe le perdant.
		FScenoEntityLock Winner;
		if (Repo.GetLock(EntityKind, EntityId, Winner))
		{
			OutLock = Winner;
			OutError = FString::Printf(TEXT("%s %s est verrouille par le pair %s"),
				*EntityKind, *EntityId, *Winner.OwnerId);
			return EScenoCollabResult::Locked;
		}
		OutError = TEXT("verrou non enregistre");
		return EScenoCollabResult::Error;
	}

	OutLock = Lock;
	return EScenoCollabResult::Ok;
}

EScenoCollabResult ScenoCollaboration::ReleaseLock(FScenoDatabase& Database,
	const FString& EntityKind, const FString& EntityId, const FString& PeerId, FString& OutError)
{
	OutError.Empty();
	if (!Database.IsOpen())
	{
		OutError = TEXT("base indisponible");
		return EScenoCollabResult::Error;
	}

	FScenoCollaborationRepo Repo(Database);
	FScenoEntityLock Existing;
	if (!Repo.GetLock(EntityKind, EntityId, Existing))
	{
		OutError = TEXT("aucun verrou sur cette entite");
		return EScenoCollabResult::NotFound;
	}
	if (Existing.OwnerId != PeerId)
	{
		OutError = FString::Printf(TEXT("le verrou appartient au pair %s"), *Existing.OwnerId);
		return EScenoCollabResult::Denied;
	}
	if (!Repo.DeleteLock(EntityKind, EntityId, PeerId))
	{
		OutError = TEXT("verrou non libere");
		return EScenoCollabResult::Error;
	}
	return EScenoCollabResult::Ok;
}

int32 ScenoCollaboration::ListLocks(FScenoDatabase& Database, const FString& ProjectId,
	TArray<FScenoEntityLock>& OutLocks)
{
	OutLocks.Reset();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		return 0;
	}
	FScenoCollaborationRepo Repo(Database);
	return Repo.ListLocks(ProjectId, OutLocks);
}

int32 ScenoCollaboration::ReleaseExpiredLocks(FScenoDatabase& Database, int64 NowUnixOverride,
	TArray<FScenoEntityLock>& OutReleased)
{
	OutReleased.Reset();
	if (!Database.IsOpen())
	{
		return 0;
	}
	const int64 Now = NowUnixOverride > 0 ? NowUnixOverride : NowUnix();
	FScenoCollaborationRepo Repo(Database);
	return Repo.DeleteLocksBefore(Now, OutReleased);
}

// ---------------------------------------------------------------------------
// Journal et conflits
// ---------------------------------------------------------------------------

EScenoCollabResult ScenoCollaboration::RecordChange(FScenoDatabase& Database,
	const FString& ProjectId, const FString& PeerId, const FString& EntityKind,
	const FString& EntityId, const FString& Op, int32 BaseRevision, const FString& Payload,
	FScenoChange& OutChange, FString& OutError)
{
	OutError.Empty();
	OutChange = FScenoChange();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		OutError = TEXT("base ou projet indisponible");
		return EScenoCollabResult::Error;
	}
	if (!IsSupportedEntityKind(EntityKind))
	{
		OutError = FString::Printf(TEXT("type d'entite non pris en charge : %s"), *EntityKind);
		return EScenoCollabResult::Error;
	}
	if (EntityId.IsEmpty() || Op.IsEmpty())
	{
		OutError = TEXT("modification sans entite ou sans operation");
		return EScenoCollabResult::Error;
	}

	FScenoCollaborationRepo Repo(Database);
	if (!ValidatePeer(Repo, ProjectId, PeerId, OutError))
	{
		return EScenoCollabResult::Error;
	}

	const int64 Now = NowUnix();
	FScenoEntityLock Lock;
	if (Repo.GetLock(EntityKind, EntityId, Lock) && Lock.OwnerId != PeerId
		&& (Lock.ExpiresAt == 0 || Lock.ExpiresAt > Now))
	{
		OutError = FString::Printf(TEXT("%s %s est verrouille par le pair %s"),
			*EntityKind, *EntityId, *Lock.OwnerId);
		return EScenoCollabResult::Locked;
	}

	int32 CurrentRevision = 0;
	const EScenoCollabResult RevisionResult =
		Repo.GetEntityRevision(ProjectId, EntityKind, EntityId, CurrentRevision);
	if (RevisionResult == EScenoCollabResult::Error)
	{
		OutError = TEXT("revision de l'entite illisible");
		return EScenoCollabResult::Error;
	}
	if (RevisionResult == EScenoCollabResult::NotFound)
	{
		// Entite absente : la seule base coherente est 0 (creation).
		CurrentRevision = 0;
	}

	FScenoChange Change;
	Change.ProjectId = ProjectId;
	Change.PeerId = PeerId;
	Change.EntityKind = EntityKind;
	Change.EntityId = EntityId;
	Change.Op = Op;
	Change.BaseRevision = BaseRevision;
	Change.Revision = CurrentRevision + 1;
	Change.Payload = Payload;
	Change.CreatedAt = Now;
	Change.State = BaseRevision == CurrentRevision
		? EScenoChangeState::Pending : EScenoChangeState::Conflict;

	FScenoTransaction Transaction(Database);
	if (!Transaction.IsActive())
	{
		OutError = TEXT("transaction de journalisation impossible");
		return EScenoCollabResult::Error;
	}

	if (!Repo.InsertChange(Change))
	{
		Transaction.Rollback();
		OutError = TEXT("modification non journalisee");
		return EScenoCollabResult::Error;
	}

	bool bConflict = Change.State == EScenoChangeState::Conflict;
	if (bConflict)
	{
		FScenoConflict Conflict;
		Conflict.ProjectId = ProjectId;
		Conflict.PeerId = PeerId;
		Conflict.EntityKind = EntityKind;
		Conflict.EntityId = EntityId;
		Conflict.BaseRevision = BaseRevision;
		Conflict.CurrentRevision = CurrentRevision;
		Conflict.CreatedAt = Now;
		if (!Repo.InsertConflict(Conflict))
		{
			Transaction.Rollback();
			OutError = TEXT("conflit non journalise");
			return EScenoCollabResult::Error;
		}
	}

	if (!Transaction.Commit())
	{
		OutError = Transaction.GetError().IsEmpty()
			? TEXT("journalisation non validee") : Transaction.GetError();
		return EScenoCollabResult::Error;
	}

	OutChange = Change;
	if (bConflict)
	{
		OutError = FString::Printf(
			TEXT("conflit sur %s : base en revision %d, revision courante %d"),
			*EntityId, BaseRevision, CurrentRevision);
		return EScenoCollabResult::Conflict;
	}
	return EScenoCollabResult::Ok;
}

int32 ScenoCollaboration::ListChanges(FScenoDatabase& Database, const FString& ProjectId,
	int64 SinceSeq, TArray<FScenoChange>& OutChanges)
{
	OutChanges.Reset();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		return 0;
	}
	FScenoCollaborationRepo Repo(Database);
	return Repo.ListChanges(ProjectId, SinceSeq, OutChanges);
}

EScenoCollabResult ScenoCollaboration::ApplyChange(FScenoDatabase& Database,
	FScenoChange& InOutChange, FString& OutError)
{
	OutError.Empty();
	if (!Database.IsOpen() || InOutChange.Seq <= 0)
	{
		OutError = TEXT("modification inconnue");
		return EScenoCollabResult::Error;
	}
	if (InOutChange.State == EScenoChangeState::Applied)
	{
		return EScenoCollabResult::Ok;
	}
	if (InOutChange.State == EScenoChangeState::Conflict)
	{
		OutError = TEXT("modification en conflit : rien n'est applique");
		return EScenoCollabResult::Conflict;
	}

	FScenoCollaborationRepo Repo(Database);

	// Seules les fixtures portent une charge utile appliquee ; les autres types sont
	// journalises, la resolution restant manuelle.
	if (InOutChange.EntityKind != TEXT("fixture"))
	{
		Repo.SetChangeState(InOutChange.Seq, EScenoChangeState::Applied);
		InOutChange.State = EScenoChangeState::Applied;
		return EScenoCollabResult::Ok;
	}

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture Fixture;
	if (!Fixtures.GetById(InOutChange.EntityId, Fixture))
	{
		OutError = TEXT("fixture introuvable : modification non appliquee");
		return EScenoCollabResult::NotFound;
	}

	if (!InOutChange.Payload.IsEmpty())
	{
		TSharedPtr<FJsonObject> Payload;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(InOutChange.Payload);
		if (!FJsonSerializer::Deserialize(Reader, Payload) || !Payload.IsValid())
		{
			OutError = TEXT("charge utile invalide");
			return EScenoCollabResult::Error;
		}

		FString Format;
		Payload->TryGetStringField(TEXT("format"), Format);
		if (Format != PayloadFormatName)
		{
			OutError = FString::Printf(TEXT("format de charge utile inconnu : %s"), *Format);
			return EScenoCollabResult::Error;
		}

		const TSharedPtr<FJsonObject>* Location = nullptr;
		if (Payload->TryGetObjectField(TEXT("location"), Location) && Location != nullptr)
		{
			Fixture.Location.X = ReadDouble(*Location, TEXT("x"), Fixture.Location.X);
			Fixture.Location.Y = ReadDouble(*Location, TEXT("y"), Fixture.Location.Y);
			Fixture.Location.Z = ReadDouble(*Location, TEXT("z"), Fixture.Location.Z);
		}
		const TSharedPtr<FJsonObject>* Rotation = nullptr;
		if (Payload->TryGetObjectField(TEXT("rotation"), Rotation) && Rotation != nullptr)
		{
			Fixture.Rotation.Pitch = ReadDouble(*Rotation, TEXT("pitch"), Fixture.Rotation.Pitch);
			Fixture.Rotation.Yaw = ReadDouble(*Rotation, TEXT("yaw"), Fixture.Rotation.Yaw);
			Fixture.Rotation.Roll = ReadDouble(*Rotation, TEXT("roll"), Fixture.Rotation.Roll);
		}
	}

	// La revision de base est la garde : si la ligne a avance depuis, l'ecriture echoue.
	Fixture.Revision = InOutChange.BaseRevision;
	int32 NewRevision = 0;
	const EScenoWriteResult Result = Fixtures.UpdateOptimistic(Fixture, NewRevision);
	if (Result == EScenoWriteResult::Ok)
	{
		Repo.SetChangeState(InOutChange.Seq, EScenoChangeState::Applied);
		InOutChange.State = EScenoChangeState::Applied;
		InOutChange.Revision = NewRevision;
		return EScenoCollabResult::Ok;
	}
	if (Result == EScenoWriteResult::NotFound)
	{
		OutError = TEXT("fixture disparue : modification non appliquee");
		return EScenoCollabResult::NotFound;
	}
	if (Result == EScenoWriteResult::Error)
	{
		OutError = TEXT("ecriture de la fixture impossible");
		return EScenoCollabResult::Error;
	}

	FScenoFixture Current;
	const int32 CurrentRevision = Fixtures.GetById(InOutChange.EntityId, Current)
		? Current.Revision : InOutChange.BaseRevision;

	FScenoTransaction Transaction(Database);
	if (Transaction.IsActive())
	{
		FScenoConflict Conflict;
		Conflict.ProjectId = InOutChange.ProjectId;
		Conflict.PeerId = InOutChange.PeerId;
		Conflict.EntityKind = InOutChange.EntityKind;
		Conflict.EntityId = InOutChange.EntityId;
		Conflict.BaseRevision = InOutChange.BaseRevision;
		Conflict.CurrentRevision = CurrentRevision;
		Conflict.CreatedAt = NowUnix();
		Repo.InsertConflict(Conflict);
		Repo.SetChangeState(InOutChange.Seq, EScenoChangeState::Conflict);
		Transaction.Commit();
	}

	InOutChange.State = EScenoChangeState::Conflict;
	OutError = FString::Printf(
		TEXT("conflit a l'application : base en revision %d, revision courante %d"),
		InOutChange.BaseRevision, CurrentRevision);
	return EScenoCollabResult::Conflict;
}

int32 ScenoCollaboration::ListConflicts(FScenoDatabase& Database, const FString& ProjectId,
	TArray<FScenoConflict>& OutConflicts, bool bIncludeResolved)
{
	OutConflicts.Reset();
	if (!Database.IsOpen() || ProjectId.IsEmpty())
	{
		return 0;
	}
	FScenoCollaborationRepo Repo(Database);
	return Repo.ListConflicts(ProjectId, OutConflicts, bIncludeResolved);
}

bool ScenoCollaboration::ResolveConflict(FScenoDatabase& Database, int64 Seq,
	const FString& Resolution, FString& OutError)
{
	OutError.Empty();
	if (!Database.IsOpen() || Seq <= 0)
	{
		OutError = TEXT("conflit inconnu");
		return false;
	}
	if (Resolution.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("resolution vide");
		return false;
	}

	FScenoCollaborationRepo Repo(Database);
	if (!Repo.SetConflictResolution(Seq, Resolution.TrimStartAndEnd()))
	{
		OutError = TEXT("conflit introuvable");
		return false;
	}
	return true;
}

// ---------------------------------------------------------------------------
// Charge utile
// ---------------------------------------------------------------------------

bool ScenoCollaboration::MakeFixtureMovePayload(const FVector& Location, const FRotator& Rotation,
	FString& OutPayload)
{
	OutPayload.Empty();

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("format"), PayloadFormatName);

	TSharedRef<FJsonObject> LocationObject = MakeShared<FJsonObject>();
	LocationObject->SetNumberField(TEXT("x"), Location.X);
	LocationObject->SetNumberField(TEXT("y"), Location.Y);
	LocationObject->SetNumberField(TEXT("z"), Location.Z);
	Root->SetObjectField(TEXT("location"), LocationObject);

	TSharedRef<FJsonObject> RotationObject = MakeShared<FJsonObject>();
	RotationObject->SetNumberField(TEXT("pitch"), Rotation.Pitch);
	RotationObject->SetNumberField(TEXT("yaw"), Rotation.Yaw);
	RotationObject->SetNumberField(TEXT("roll"), Rotation.Roll);
	Root->SetObjectField(TEXT("rotation"), RotationObject);

	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&OutPayload);
	return FJsonSerializer::Serialize(Root, Writer);
}

const TCHAR* ScenoCollaboration::ChangeStateLabel(EScenoChangeState State)
{
	switch (State)
	{
	case EScenoChangeState::Conflict:
		return TEXT("conflit");
	case EScenoChangeState::Applied:
		return TEXT("applique");
	case EScenoChangeState::Pending:
	default:
		return TEXT("en attente");
	}
}
