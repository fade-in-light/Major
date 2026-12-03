// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoCollaborationRepo.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoRepoInternal.h"

namespace
{
	int64 ReadInt64(const FSQLitePreparedStatement& Statement, const TCHAR* Column)
	{
		int64 Value = 0;
		Statement.GetColumnValueByName(Column, Value);
		return Value;
	}

	void ReadPeer(const FSQLitePreparedStatement& Statement, FScenoPeer& OutPeer)
	{
		OutPeer.Id = ScenoRepo::ReadString(Statement, TEXT("id"));
		OutPeer.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
		OutPeer.DisplayName = ScenoRepo::ReadString(Statement, TEXT("display_name"));
		OutPeer.SessionId = ScenoRepo::ReadString(Statement, TEXT("session_id"));
		OutPeer.Color = ScenoRepo::ReadString(Statement, TEXT("color"));
		OutPeer.JoinedAt = ReadInt64(Statement, TEXT("joined_at"));
		OutPeer.LastSeen = ReadInt64(Statement, TEXT("last_seen"));
	}

	void ReadLock(const FSQLitePreparedStatement& Statement, FScenoEntityLock& OutLock)
	{
		OutLock.EntityKind = ScenoRepo::ReadString(Statement, TEXT("entity_kind"));
		OutLock.EntityId = ScenoRepo::ReadString(Statement, TEXT("entity_id"));
		OutLock.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
		OutLock.OwnerId = ScenoRepo::ReadString(Statement, TEXT("owner_id"));
		OutLock.AcquiredAt = ReadInt64(Statement, TEXT("acquired_at"));
		OutLock.ExpiresAt = ReadInt64(Statement, TEXT("expires_at"));
	}

	void ReadChange(const FSQLitePreparedStatement& Statement, FScenoChange& OutChange)
	{
		OutChange.Seq = ReadInt64(Statement, TEXT("seq"));
		OutChange.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
		OutChange.PeerId = ScenoRepo::ReadString(Statement, TEXT("peer_id"));
		OutChange.EntityKind = ScenoRepo::ReadString(Statement, TEXT("entity_kind"));
		OutChange.EntityId = ScenoRepo::ReadString(Statement, TEXT("entity_id"));
		OutChange.Op = ScenoRepo::ReadString(Statement, TEXT("op"));
		OutChange.BaseRevision = ScenoRepo::ReadInt(Statement, TEXT("base_revision"));
		OutChange.Revision = ScenoRepo::ReadInt(Statement, TEXT("revision"));
		OutChange.State = static_cast<EScenoChangeState>(ScenoRepo::ReadInt(Statement, TEXT("state")));
		OutChange.Payload = ScenoRepo::ReadString(Statement, TEXT("payload"));
		OutChange.CreatedAt = ReadInt64(Statement, TEXT("created_at"));
	}

	void ReadConflict(const FSQLitePreparedStatement& Statement, FScenoConflict& OutConflict)
	{
		OutConflict.Seq = ReadInt64(Statement, TEXT("seq"));
		OutConflict.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
		OutConflict.PeerId = ScenoRepo::ReadString(Statement, TEXT("peer_id"));
		OutConflict.EntityKind = ScenoRepo::ReadString(Statement, TEXT("entity_kind"));
		OutConflict.EntityId = ScenoRepo::ReadString(Statement, TEXT("entity_id"));
		OutConflict.BaseRevision = ScenoRepo::ReadInt(Statement, TEXT("base_revision"));
		OutConflict.CurrentRevision = ScenoRepo::ReadInt(Statement, TEXT("current_revision"));
		OutConflict.CreatedAt = ReadInt64(Statement, TEXT("created_at"));
		OutConflict.Resolution = ScenoRepo::ReadString(Statement, TEXT("resolution"));
	}

	int64 LastInsertRowId(FSQLiteDatabase& Handle)
	{
		int64 RowId = 0;
		Handle.Execute(TEXT("SELECT last_insert_rowid() AS rowid;"),
			[&RowId](const FSQLitePreparedStatement& Statement)
			{
				Statement.GetColumnValueByName(TEXT("rowid"), RowId);
				return ESQLitePreparedStatementExecuteRowResult::Continue;
			});
		return RowId;
	}

	int32 ChangedRows(FSQLiteDatabase& Handle)
	{
		int32 Changed = 0;
		Handle.Execute(TEXT("SELECT changes();"),
			[&Changed](const FSQLitePreparedStatement& Statement)
			{
				Statement.GetColumnValueByIndex(0, Changed);
				return ESQLitePreparedStatementExecuteRowResult::Continue;
			});
		return Changed;
	}
}

// ---------------------------------------------------------------------------
// Presence
// ---------------------------------------------------------------------------

bool FScenoCollaborationRepo::InsertPeer(FScenoPeer& InOutPeer)
{
	if (InOutPeer.ProjectId.IsEmpty())
	{
		return false;
	}
	if (InOutPeer.Id.IsEmpty())
	{
		InOutPeer.Id = ScenoRepo::NewId();
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO collab_peer (id, project_id, display_name, session_id, color, joined_at, last_seen) ")
		TEXT("VALUES (:id, :project, :name, :session, :color, :joined, :seen);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), InOutPeer.Id);
	Statement.SetBindingValueByName(TEXT(":project"), InOutPeer.ProjectId);
	Statement.SetBindingValueByName(TEXT(":name"), InOutPeer.DisplayName);
	Statement.SetBindingValueByName(TEXT(":session"), InOutPeer.SessionId);
	Statement.SetBindingValueByName(TEXT(":color"), InOutPeer.Color);
	Statement.SetBindingValueByName(TEXT(":joined"), InOutPeer.JoinedAt);
	Statement.SetBindingValueByName(TEXT(":seen"), InOutPeer.LastSeen);
	return Statement.Execute();
}

bool FScenoCollaborationRepo::TouchPeer(const FString& PeerId, int64 LastSeen)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE collab_peer SET last_seen = :seen WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":seen"), LastSeen);
	Statement.SetBindingValueByName(TEXT(":id"), PeerId);
	if (!Statement.Execute())
	{
		return false;
	}
	return ChangedRows(Database.GetHandle()) > 0;
}

bool FScenoCollaborationRepo::DeletePeer(const FString& PeerId)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM collab_peer WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), PeerId);
	return Statement.Execute();
}

bool FScenoCollaborationRepo::GetPeer(const FString& PeerId, FScenoPeer& OutPeer)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, display_name, session_id, color, joined_at, last_seen ")
		TEXT("FROM collab_peer WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), PeerId);
	const int64 Rows = Statement.Execute([&OutPeer](const FSQLitePreparedStatement& InStatement)
	{
		ReadPeer(InStatement, OutPeer);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Rows == 1;
}

int32 FScenoCollaborationRepo::ListPeers(const FString& ProjectId, int64 MinLastSeen,
	TArray<FScenoPeer>& OutPeers)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, display_name, session_id, color, joined_at, last_seen ")
		TEXT("FROM collab_peer WHERE project_id = :project AND last_seen >= :min ")
		TEXT("ORDER BY display_name, id;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.SetBindingValueByName(TEXT(":min"), MinLastSeen);
	Statement.Execute([&OutPeers](const FSQLitePreparedStatement& InStatement)
	{
		FScenoPeer Peer;
		ReadPeer(InStatement, Peer);
		OutPeers.Add(Peer);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutPeers.Num();
}

int32 FScenoCollaborationRepo::DeletePeersBefore(const FString& ProjectId, int64 Cutoff,
	TArray<FString>& OutRemovedIds)
{
	FSQLitePreparedStatement Select = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id FROM collab_peer WHERE project_id = :project AND last_seen < :cutoff;"));
	if (!Select.IsValid())
	{
		return 0;
	}

	Select.SetBindingValueByName(TEXT(":project"), ProjectId);
	Select.SetBindingValueByName(TEXT(":cutoff"), Cutoff);
	TArray<FString> StaleIds;
	Select.Execute([&StaleIds](const FSQLitePreparedStatement& InStatement)
	{
		StaleIds.Add(ScenoRepo::ReadString(InStatement, TEXT("id")));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	for (const FString& Id : StaleIds)
	{
		if (DeletePeer(Id))
		{
			OutRemovedIds.Add(Id);
		}
	}
	return OutRemovedIds.Num();
}

// ---------------------------------------------------------------------------
// Verrous
// ---------------------------------------------------------------------------

bool FScenoCollaborationRepo::InsertLock(const FScenoEntityLock& Lock)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO collab_lock (entity_kind, entity_id, project_id, owner_id, acquired_at, expires_at) ")
		TEXT("VALUES (:kind, :entity, :project, :owner, :acquired, :expires);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":kind"), Lock.EntityKind);
	Statement.SetBindingValueByName(TEXT(":entity"), Lock.EntityId);
	Statement.SetBindingValueByName(TEXT(":project"), Lock.ProjectId);
	Statement.SetBindingValueByName(TEXT(":owner"), Lock.OwnerId);
	Statement.SetBindingValueByName(TEXT(":acquired"), Lock.AcquiredAt);
	Statement.SetBindingValueByName(TEXT(":expires"), Lock.ExpiresAt);
	return Statement.Execute();
}

bool FScenoCollaborationRepo::UpdateLockExpiry(const FString& EntityKind, const FString& EntityId,
	const FString& OwnerId, int64 ExpiresAt)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE collab_lock SET expires_at = :expires ")
		TEXT("WHERE entity_kind = :kind AND entity_id = :entity AND owner_id = :owner;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":expires"), ExpiresAt);
	Statement.SetBindingValueByName(TEXT(":kind"), EntityKind);
	Statement.SetBindingValueByName(TEXT(":entity"), EntityId);
	Statement.SetBindingValueByName(TEXT(":owner"), OwnerId);
	if (!Statement.Execute())
	{
		return false;
	}
	return ChangedRows(Database.GetHandle()) > 0;
}

bool FScenoCollaborationRepo::GetLock(const FString& EntityKind, const FString& EntityId,
	FScenoEntityLock& OutLock)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT entity_kind, entity_id, project_id, owner_id, acquired_at, expires_at ")
		TEXT("FROM collab_lock WHERE entity_kind = :kind AND entity_id = :entity;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":kind"), EntityKind);
	Statement.SetBindingValueByName(TEXT(":entity"), EntityId);
	const int64 Rows = Statement.Execute([&OutLock](const FSQLitePreparedStatement& InStatement)
	{
		ReadLock(InStatement, OutLock);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Rows == 1;
}

bool FScenoCollaborationRepo::DeleteLock(const FString& EntityKind, const FString& EntityId,
	const FString& OwnerId)
{
	FSQLitePreparedStatement Statement = OwnerId.IsEmpty()
		? Database.GetHandle().PrepareStatement(
			TEXT("DELETE FROM collab_lock WHERE entity_kind = :kind AND entity_id = :entity;"))
		: Database.GetHandle().PrepareStatement(
			TEXT("DELETE FROM collab_lock WHERE entity_kind = :kind AND entity_id = :entity ")
			TEXT("AND owner_id = :owner;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":kind"), EntityKind);
	Statement.SetBindingValueByName(TEXT(":entity"), EntityId);
	if (!OwnerId.IsEmpty())
	{
		Statement.SetBindingValueByName(TEXT(":owner"), OwnerId);
	}
	if (!Statement.Execute())
	{
		return false;
	}
	return ChangedRows(Database.GetHandle()) > 0;
}

int32 FScenoCollaborationRepo::ListLocks(const FString& ProjectId, TArray<FScenoEntityLock>& OutLocks)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT entity_kind, entity_id, project_id, owner_id, acquired_at, expires_at ")
		TEXT("FROM collab_lock WHERE project_id = :project ORDER BY entity_kind, entity_id;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&OutLocks](const FSQLitePreparedStatement& InStatement)
	{
		FScenoEntityLock Lock;
		ReadLock(InStatement, Lock);
		OutLocks.Add(Lock);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutLocks.Num();
}

int32 FScenoCollaborationRepo::DeleteLocksBefore(int64 Now, TArray<FScenoEntityLock>& OutRemoved)
{
	FSQLitePreparedStatement Select = Database.GetHandle().PrepareStatement(
		TEXT("SELECT entity_kind, entity_id, project_id, owner_id, acquired_at, expires_at ")
		TEXT("FROM collab_lock WHERE expires_at > 0 AND expires_at <= :now;"));
	if (!Select.IsValid())
	{
		return 0;
	}

	Select.SetBindingValueByName(TEXT(":now"), Now);
	TArray<FScenoEntityLock> Expired;
	Select.Execute([&Expired](const FSQLitePreparedStatement& InStatement)
	{
		FScenoEntityLock Lock;
		ReadLock(InStatement, Lock);
		Expired.Add(Lock);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	for (const FScenoEntityLock& Lock : Expired)
	{
		if (DeleteLock(Lock.EntityKind, Lock.EntityId, Lock.OwnerId))
		{
			OutRemoved.Add(Lock);
		}
	}
	return OutRemoved.Num();
}

// ---------------------------------------------------------------------------
// Journal
// ---------------------------------------------------------------------------

bool FScenoCollaborationRepo::InsertChange(FScenoChange& InOutChange)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO collab_change (project_id, peer_id, entity_kind, entity_id, op, ")
		TEXT("base_revision, revision, state, payload, created_at) ")
		TEXT("VALUES (:project, :peer, :kind, :entity, :op, :base, :revision, :state, :payload, :created);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":project"), InOutChange.ProjectId);
	Statement.SetBindingValueByName(TEXT(":peer"), InOutChange.PeerId);
	Statement.SetBindingValueByName(TEXT(":kind"), InOutChange.EntityKind);
	Statement.SetBindingValueByName(TEXT(":entity"), InOutChange.EntityId);
	Statement.SetBindingValueByName(TEXT(":op"), InOutChange.Op);
	Statement.SetBindingValueByName(TEXT(":base"), InOutChange.BaseRevision);
	Statement.SetBindingValueByName(TEXT(":revision"), InOutChange.Revision);
	Statement.SetBindingValueByName(TEXT(":state"), static_cast<int32>(InOutChange.State));
	Statement.SetBindingValueByName(TEXT(":payload"), InOutChange.Payload);
	Statement.SetBindingValueByName(TEXT(":created"), InOutChange.CreatedAt);
	if (!Statement.Execute())
	{
		return false;
	}

	InOutChange.Seq = LastInsertRowId(Database.GetHandle());
	return true;
}

int32 FScenoCollaborationRepo::ListChanges(const FString& ProjectId, int64 SinceSeq,
	TArray<FScenoChange>& OutChanges)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT seq, project_id, peer_id, entity_kind, entity_id, op, base_revision, revision, ")
		TEXT("state, payload, created_at FROM collab_change ")
		TEXT("WHERE project_id = :project AND seq > :since ORDER BY seq;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.SetBindingValueByName(TEXT(":since"), SinceSeq);
	Statement.Execute([&OutChanges](const FSQLitePreparedStatement& InStatement)
	{
		FScenoChange Change;
		ReadChange(InStatement, Change);
		OutChanges.Add(Change);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutChanges.Num();
}

bool FScenoCollaborationRepo::SetChangeState(int64 Seq, EScenoChangeState State)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE collab_change SET state = :state WHERE seq = :seq;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":state"), static_cast<int32>(State));
	Statement.SetBindingValueByName(TEXT(":seq"), Seq);
	if (!Statement.Execute())
	{
		return false;
	}
	return ChangedRows(Database.GetHandle()) > 0;
}

// ---------------------------------------------------------------------------
// Conflits
// ---------------------------------------------------------------------------

bool FScenoCollaborationRepo::InsertConflict(FScenoConflict& InOutConflict)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO collab_conflict (project_id, peer_id, entity_kind, entity_id, ")
		TEXT("base_revision, current_revision, created_at, resolution) ")
		TEXT("VALUES (:project, :peer, :kind, :entity, :base, :current, :created, :resolution);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":project"), InOutConflict.ProjectId);
	Statement.SetBindingValueByName(TEXT(":peer"), InOutConflict.PeerId);
	Statement.SetBindingValueByName(TEXT(":kind"), InOutConflict.EntityKind);
	Statement.SetBindingValueByName(TEXT(":entity"), InOutConflict.EntityId);
	Statement.SetBindingValueByName(TEXT(":base"), InOutConflict.BaseRevision);
	Statement.SetBindingValueByName(TEXT(":current"), InOutConflict.CurrentRevision);
	Statement.SetBindingValueByName(TEXT(":created"), InOutConflict.CreatedAt);
	Statement.SetBindingValueByName(TEXT(":resolution"), InOutConflict.Resolution);
	if (!Statement.Execute())
	{
		return false;
	}

	InOutConflict.Seq = LastInsertRowId(Database.GetHandle());
	return true;
}

int32 FScenoCollaborationRepo::ListConflicts(const FString& ProjectId,
	TArray<FScenoConflict>& OutConflicts, bool bIncludeResolved)
{
	const TCHAR* Sql = bIncludeResolved
		? TEXT("SELECT seq, project_id, peer_id, entity_kind, entity_id, base_revision, ")
			TEXT("current_revision, created_at, resolution FROM collab_conflict ")
			TEXT("WHERE project_id = :project ORDER BY seq;")
		: TEXT("SELECT seq, project_id, peer_id, entity_kind, entity_id, base_revision, ")
			TEXT("current_revision, created_at, resolution FROM collab_conflict ")
			TEXT("WHERE project_id = :project AND resolution = '' ORDER BY seq;");
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(Sql);
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&OutConflicts](const FSQLitePreparedStatement& InStatement)
	{
		FScenoConflict Conflict;
		ReadConflict(InStatement, Conflict);
		OutConflicts.Add(Conflict);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutConflicts.Num();
}

bool FScenoCollaborationRepo::SetConflictResolution(int64 Seq, const FString& Resolution)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE collab_conflict SET resolution = :resolution WHERE seq = :seq;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":resolution"), Resolution);
	Statement.SetBindingValueByName(TEXT(":seq"), Seq);
	if (!Statement.Execute())
	{
		return false;
	}
	return ChangedRows(Database.GetHandle()) > 0;
}

// ---------------------------------------------------------------------------
// Revisions
// ---------------------------------------------------------------------------

EScenoCollabResult FScenoCollaborationRepo::GetEntityRevision(const FString& ProjectId,
	const FString& EntityKind, const FString& EntityId, int32& OutRevision)
{
	OutRevision = 0;
	FString Table;
	bool bProjectScoped = true;
	bool bHasRevision = true;
	if (EntityKind == TEXT("fixture"))
	{
		Table = TEXT("fixture");
	}
	else if (EntityKind == TEXT("layer"))
	{
		Table = TEXT("layer");
	}
	else if (EntityKind == TEXT("cable"))
	{
		Table = TEXT("cable");
	}
	else if (EntityKind == TEXT("circuit"))
	{
		Table = TEXT("circuit");
	}
	else if (EntityKind == TEXT("type"))
	{
		// La bibliotheque de types est globale : pas de project_id et pas de revision.
		Table = TEXT("fixture_type");
		bProjectScoped = false;
		bHasRevision = false;
	}
	else
	{
		return EScenoCollabResult::Error;
	}

	const FString Columns = bHasRevision ? TEXT("revision") : TEXT("0 AS revision");
	const FString Filter = bProjectScoped
		? TEXT("WHERE id = :id AND project_id = :project")
		: TEXT("WHERE id = :id");
	const FString Sql = FString::Printf(TEXT("SELECT %s FROM %s %s;"), *Columns, *Table, *Filter);

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(*Sql);
	if (!Statement.IsValid())
	{
		return EScenoCollabResult::Error;
	}

	Statement.SetBindingValueByName(TEXT(":id"), EntityId);
	if (bProjectScoped)
	{
		Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	}

	int64 Rows = 0;
	Statement.Execute([&OutRevision, &Rows](const FSQLitePreparedStatement& InStatement)
	{
		++Rows;
		InStatement.GetColumnValueByName(TEXT("revision"), OutRevision);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Rows == 1 ? EScenoCollabResult::Ok : EScenoCollabResult::NotFound;
}
