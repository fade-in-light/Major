// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoStateRepo.h"

#include "Db/ScenoDatabase.h"
#include "SQLitePreparedStatement.h"

namespace
{
	const TCHAR* SelectColumns =
		TEXT("SELECT id, project_id, kind, meta_json, payload, updated_at FROM sceno_state");
}

FScenoStateRecord FScenoStateRepo::Read(const FSQLitePreparedStatement& Statement)
{
	FScenoStateRecord Record;
	Statement.GetColumnValueByName(TEXT("id"), Record.Id);
	Statement.GetColumnValueByName(TEXT("project_id"), Record.ProjectId);
	Statement.GetColumnValueByName(TEXT("kind"), Record.Kind);
	Statement.GetColumnValueByName(TEXT("meta_json"), Record.MetaJson);
	Statement.GetColumnValueByName(TEXT("payload"), Record.Data);
	Statement.GetColumnValueByName(TEXT("updated_at"), Record.UpdatedAt);
	return Record;
}

bool FScenoStateRepo::Save(const FString& Id, const FString& ProjectId, const FString& Kind,
	const FString& MetaJson, const TArray<uint8>& Data)
{
	if (Id.IsEmpty() || ProjectId.IsEmpty() || Kind.IsEmpty())
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO sceno_state (id, project_id, kind, meta_json, payload, updated_at) ")
		TEXT("VALUES (:id, :project, :kind, :meta, :payload, :updated) ")
		TEXT("ON CONFLICT(id) DO UPDATE SET project_id = excluded.project_id, kind = excluded.kind, ")
		TEXT("meta_json = excluded.meta_json, payload = excluded.payload, updated_at = excluded.updated_at;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.SetBindingValueByName(TEXT(":kind"), Kind);
	Statement.SetBindingValueByName(TEXT(":meta"), MetaJson);
	// payload est NOT NULL : un blob vide doit etre lie a un pointeur valide de taille 0,
	// sinon SQLite recoit NULL et refuse l'ecriture.
	static const uint8 EmptyPayload = 0;
	const void* Payload = Data.Num() > 0 ? static_cast<const void*>(Data.GetData())
		: static_cast<const void*>(&EmptyPayload);
	Statement.SetBindingValueByName(TEXT(":payload"), Payload, Data.Num());
	Statement.SetBindingValueByName(TEXT(":updated"), FDateTime::UtcNow().ToUnixTimestamp());
	return Statement.Execute();
}

bool FScenoStateRepo::Load(const FString& Id, FScenoStateRecord& OutRecord)
{
	const FString Sql = FString::Printf(TEXT("%s WHERE id = :id;"), SelectColumns);
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(*Sql);
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	bool bFound = false;
	const int64 Rows = Statement.Execute([&OutRecord, &bFound](const FSQLitePreparedStatement& InStatement)
	{
		OutRecord = FScenoStateRepo::Read(InStatement);
		bFound = true;
		return ESQLitePreparedStatementExecuteRowResult::Stop;
	});
	return bFound && Rows > 0;
}

int32 FScenoStateRepo::ListByKind(const FString& ProjectId, const FString& Kind,
	TArray<FScenoStateRecord>& OutRecords)
{
	const FString Sql = FString::Printf(
		TEXT("%s WHERE project_id = :project AND kind = :kind ORDER BY updated_at DESC;"), SelectColumns);
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(*Sql);
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.SetBindingValueByName(TEXT(":kind"), Kind);
	Statement.Execute([&OutRecords](const FSQLitePreparedStatement& InStatement)
	{
		OutRecords.Add(FScenoStateRepo::Read(InStatement));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutRecords.Num();
}

bool FScenoStateRepo::Delete(const FString& Id)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM sceno_state WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":id"), Id);
	return Statement.Execute();
}
