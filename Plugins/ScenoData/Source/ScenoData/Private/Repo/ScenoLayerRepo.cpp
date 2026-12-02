// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoLayerRepo.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoRepoInternal.h"

namespace
{
	FScenoLayer ReadLayer(const FSQLitePreparedStatement& Statement)
	{
		FScenoLayer Layer;
		Layer.Id = ScenoRepo::ReadString(Statement, TEXT("id"));
		Layer.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
		Layer.Name = ScenoRepo::ReadString(Statement, TEXT("name"));
		Layer.bVisible = ScenoRepo::ReadBool(Statement, TEXT("visible"));
		Layer.SortOrder = ScenoRepo::ReadInt(Statement, TEXT("sort_order"));
		Layer.Color = ScenoRepo::ReadString(Statement, TEXT("color"));
		Layer.bLocked = ScenoRepo::ReadBool(Statement, TEXT("locked"));
		Layer.Revision = ScenoRepo::ReadInt(Statement, TEXT("revision"));
		return Layer;
	}
}

bool FScenoLayerRepo::Create(FScenoLayer& InOutLayer)
{
	if (InOutLayer.ProjectId.IsEmpty())
	{
		return false;
	}

	if (InOutLayer.Id.IsEmpty())
	{
		InOutLayer.Id = ScenoRepo::NewId();
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO layer (id, project_id, name, visible, sort_order, color, locked) ")
		TEXT("VALUES (:id, :project, :name, :visible, :sort_order, :color, :locked);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), InOutLayer.Id);
	Statement.SetBindingValueByName(TEXT(":project"), InOutLayer.ProjectId);
	Statement.SetBindingValueByName(TEXT(":name"), InOutLayer.Name);
	Statement.SetBindingValueByName(TEXT(":visible"), static_cast<int32>(InOutLayer.bVisible ? 1 : 0));
	Statement.SetBindingValueByName(TEXT(":sort_order"), InOutLayer.SortOrder);
	Statement.SetBindingValueByName(TEXT(":color"), InOutLayer.Color);
	Statement.SetBindingValueByName(TEXT(":locked"), static_cast<int32>(InOutLayer.bLocked ? 1 : 0));
	return Statement.Execute();
}

bool FScenoLayerRepo::Update(const FScenoLayer& Layer)
{
	if (Layer.Id.IsEmpty())
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE layer SET name = :name, visible = :visible, sort_order = :sort_order, ")
		TEXT("color = :color, locked = :locked, ")
		TEXT("revision = revision + 1 WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":name"), Layer.Name);
	Statement.SetBindingValueByName(TEXT(":visible"), static_cast<int32>(Layer.bVisible ? 1 : 0));
	Statement.SetBindingValueByName(TEXT(":sort_order"), Layer.SortOrder);
	Statement.SetBindingValueByName(TEXT(":color"), Layer.Color);
	Statement.SetBindingValueByName(TEXT(":locked"), static_cast<int32>(Layer.bLocked ? 1 : 0));
	Statement.SetBindingValueByName(TEXT(":id"), Layer.Id);
	return Statement.Execute();
}

bool FScenoLayerRepo::GetById(const FString& Id, FScenoLayer& OutLayer)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, name, visible, sort_order, color, locked, revision ")
		TEXT("FROM layer WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	const int64 Rows = Statement.Execute([&OutLayer](const FSQLitePreparedStatement& InStatement)
	{
		OutLayer = ReadLayer(InStatement);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	return Rows == 1;
}

bool FScenoLayerRepo::Delete(const FString& Id)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM layer WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	return Statement.Execute();
}

TArray<FScenoLayer> FScenoLayerRepo::ListByProject(const FString& ProjectId)
{
	TArray<FScenoLayer> Layers;
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, name, visible, sort_order, color, locked, revision FROM layer ")
		TEXT("WHERE project_id = :project ORDER BY sort_order, name;"));
	if (!Statement.IsValid())
	{
		return Layers;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&Layers](const FSQLitePreparedStatement& InStatement)
	{
		Layers.Add(ReadLayer(InStatement));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Layers;
}
