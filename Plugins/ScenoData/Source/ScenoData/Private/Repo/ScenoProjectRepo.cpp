// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoProjectRepo.h"

#include "Db/ScenoDatabase.h"
#include "Db/ScenoTransaction.h"
#include "Repo/ScenoRepoInternal.h"

bool FScenoProjectRepo::Create(FScenoProject& InOutProject)
{
	if (InOutProject.Name.IsEmpty())
	{
		return false;
	}

	if (InOutProject.Id.IsEmpty())
	{
		InOutProject.Id = ScenoRepo::NewId();
	}

	const int64 Now = ScenoRepo::NowUnix();
	if (InOutProject.CreatedAt == 0)
	{
		InOutProject.CreatedAt = Now;
	}
	InOutProject.UpdatedAt = Now;
	InOutProject.SchemaVersion = FScenoDatabase::GetSoftwareSchemaVersion();

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO project (id, name, created_at, updated_at, schema_version) ")
		TEXT("VALUES (:id, :name, :created_at, :updated_at, :schema_version);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), InOutProject.Id);
	Statement.SetBindingValueByName(TEXT(":name"), InOutProject.Name);
	Statement.SetBindingValueByName(TEXT(":created_at"), InOutProject.CreatedAt);
	Statement.SetBindingValueByName(TEXT(":updated_at"), InOutProject.UpdatedAt);
	Statement.SetBindingValueByName(TEXT(":schema_version"), InOutProject.SchemaVersion);
	return Statement.Execute();
}

bool FScenoProjectRepo::Update(const FScenoProject& Project)
{
	if (Project.Id.IsEmpty())
	{
		return false;
	}

	const int64 UpdatedAt = ScenoRepo::NowUnix();

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE project SET name = :name, updated_at = :updated_at WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":name"), Project.Name);
	Statement.SetBindingValueByName(TEXT(":updated_at"), UpdatedAt);
	Statement.SetBindingValueByName(TEXT(":id"), Project.Id);

	if (!Statement.Execute())
	{
		return false;
	}

	int32 Changed = 0;
	Database.GetHandle().Execute(TEXT("SELECT changes();"),
		[&Changed](const FSQLitePreparedStatement& InStatement)
		{
			InStatement.GetColumnValueByIndex(0, Changed);
			return ESQLitePreparedStatementExecuteRowResult::Continue;
		});
	return Changed > 0;
}

bool FScenoProjectRepo::GetById(const FString& Id, FScenoProject& OutProject)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, name, created_at, updated_at, schema_version FROM project WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	const int64 Rows = Statement.Execute([&OutProject](const FSQLitePreparedStatement& InStatement)
	{
		OutProject.Id = ScenoRepo::ReadString(InStatement, TEXT("id"));
		OutProject.Name = ScenoRepo::ReadString(InStatement, TEXT("name"));
		OutProject.CreatedAt = ScenoRepo::ReadInt(InStatement, TEXT("created_at"));
		OutProject.UpdatedAt = ScenoRepo::ReadInt(InStatement, TEXT("updated_at"));
		OutProject.SchemaVersion = ScenoRepo::ReadInt(InStatement, TEXT("schema_version"));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	return Rows == 1;
}

bool FScenoProjectRepo::Exists(const FString& Id)
{
	FScenoProject Project;
	return GetById(Id, Project);
}

bool FScenoProjectRepo::Delete(const FString& Id)
{
	if (Id.IsEmpty())
	{
		return false;
	}

	FScenoTransaction Transaction(Database);
	if (!Transaction.IsActive())
	{
		return false;
	}

	const TCHAR* ChildTables[] = { TEXT("fixture"), TEXT("cable"), TEXT("inventory_item"), TEXT("layer") };
	for (const TCHAR* Table : ChildTables)
	{
		const FString Sql = FString::Printf(TEXT("DELETE FROM %s WHERE project_id = :project;"), Table);
		FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(*Sql);
		Statement.SetBindingValueByName(TEXT(":project"), Id);
		if (!Statement.Execute())
		{
			Transaction.Rollback();
			return false;
		}
	}

	FSQLitePreparedStatement DeleteProject = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM project WHERE id = :id;"));
	DeleteProject.SetBindingValueByName(TEXT(":id"), Id);
	if (!DeleteProject.Execute())
	{
		Transaction.Rollback();
		return false;
	}

	return Transaction.Commit();
}

TArray<FScenoProject> FScenoProjectRepo::List()
{
	TArray<FScenoProject> Projects;
	Database.GetHandle().Execute(
		TEXT("SELECT id, name, created_at, updated_at, schema_version FROM project ORDER BY name;"),
		[&Projects](const FSQLitePreparedStatement& InStatement)
		{
			FScenoProject Project;
			Project.Id = ScenoRepo::ReadString(InStatement, TEXT("id"));
			Project.Name = ScenoRepo::ReadString(InStatement, TEXT("name"));
			Project.CreatedAt = ScenoRepo::ReadInt(InStatement, TEXT("created_at"));
			Project.UpdatedAt = ScenoRepo::ReadInt(InStatement, TEXT("updated_at"));
			Project.SchemaVersion = ScenoRepo::ReadInt(InStatement, TEXT("schema_version"));
			Projects.Add(Project);
			return ESQLitePreparedStatementExecuteRowResult::Continue;
		});
	return Projects;
}
