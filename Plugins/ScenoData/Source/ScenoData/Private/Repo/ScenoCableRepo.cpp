// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoCableRepo.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoRepoInternal.h"

namespace
{
	void ReadCable(const FSQLitePreparedStatement& Statement, FScenoCable& OutCable)
	{
		OutCable.Id = ScenoRepo::ReadString(Statement, TEXT("id"));
		OutCable.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
		OutCable.FromFixture = ScenoRepo::ReadString(Statement, TEXT("from_fixture"));
		OutCable.ToFixture = ScenoRepo::ReadString(Statement, TEXT("to_fixture"));
		OutCable.Connector = ScenoRepo::ReadString(Statement, TEXT("connector"));
		OutCable.LengthM = ScenoRepo::ReadDouble(Statement, TEXT("length_m"));
		OutCable.Notes = ScenoRepo::ReadString(Statement, TEXT("notes"));
		OutCable.Label = ScenoRepo::ReadString(Statement, TEXT("label"));
		OutCable.Revision = ScenoRepo::ReadInt(Statement, TEXT("revision"));
	}
}

bool FScenoCableRepo::Create(FScenoCable& InOutCable)
{
	if (InOutCable.ProjectId.IsEmpty())
	{
		return false;
	}

	if (InOutCable.Id.IsEmpty())
	{
		InOutCable.Id = ScenoRepo::NewId();
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO cable (id, project_id, from_fixture, to_fixture, connector, length_m, notes, label) ")
		TEXT("VALUES (:id, :project, :from, :to, :connector, :length, :notes, :label);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), InOutCable.Id);
	Statement.SetBindingValueByName(TEXT(":project"), InOutCable.ProjectId);
	Statement.SetBindingValueByName(TEXT(":from"), InOutCable.FromFixture);
	Statement.SetBindingValueByName(TEXT(":to"), InOutCable.ToFixture);
	Statement.SetBindingValueByName(TEXT(":connector"), InOutCable.Connector);
	Statement.SetBindingValueByName(TEXT(":length"), InOutCable.LengthM);
	Statement.SetBindingValueByName(TEXT(":notes"), InOutCable.Notes);
	Statement.SetBindingValueByName(TEXT(":label"), InOutCable.Label);
	return Statement.Execute();
}

bool FScenoCableRepo::Update(const FScenoCable& Cable)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE cable SET from_fixture = :from, to_fixture = :to, connector = :connector, ")
		TEXT("length_m = :length, notes = :notes, label = :label, revision = revision + 1 WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":from"), Cable.FromFixture);
	Statement.SetBindingValueByName(TEXT(":to"), Cable.ToFixture);
	Statement.SetBindingValueByName(TEXT(":connector"), Cable.Connector);
	Statement.SetBindingValueByName(TEXT(":length"), Cable.LengthM);
	Statement.SetBindingValueByName(TEXT(":notes"), Cable.Notes);
	Statement.SetBindingValueByName(TEXT(":label"), Cable.Label);
	Statement.SetBindingValueByName(TEXT(":id"), Cable.Id);
	return Statement.Execute();
}

bool FScenoCableRepo::GetById(const FString& Id, FScenoCable& OutCable)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, from_fixture, to_fixture, connector, length_m, notes, label, ")
		TEXT("revision FROM cable WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	const int64 Rows = Statement.Execute([&OutCable](const FSQLitePreparedStatement& InStatement)
	{
		ReadCable(InStatement, OutCable);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	return Rows == 1;
}

bool FScenoCableRepo::Delete(const FString& Id)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM cable WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	return Statement.Execute();
}

int32 FScenoCableRepo::ListByProject(const FString& ProjectId, TArray<FScenoCable>& OutCables)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, from_fixture, to_fixture, connector, length_m, notes, label, ")
		TEXT("revision FROM cable WHERE project_id = :project ORDER BY id;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&OutCables](const FSQLitePreparedStatement& InStatement)
	{
		FScenoCable Cable;
		ReadCable(InStatement, Cable);
		OutCables.Add(Cable);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutCables.Num();
}
