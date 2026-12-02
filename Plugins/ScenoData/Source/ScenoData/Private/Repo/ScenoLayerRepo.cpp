// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoLayerRepo.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoRepoInternal.h"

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
		TEXT("INSERT INTO layer (id, project_id, name, visible, sort_order) ")
		TEXT("VALUES (:id, :project, :name, :visible, :sort_order);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), InOutLayer.Id);
	Statement.SetBindingValueByName(TEXT(":project"), InOutLayer.ProjectId);
	Statement.SetBindingValueByName(TEXT(":name"), InOutLayer.Name);
	Statement.SetBindingValueByName(TEXT(":visible"), static_cast<int32>(InOutLayer.bVisible ? 1 : 0));
	Statement.SetBindingValueByName(TEXT(":sort_order"), InOutLayer.SortOrder);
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
		TEXT("revision = revision + 1 WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":name"), Layer.Name);
	Statement.SetBindingValueByName(TEXT(":visible"), static_cast<int32>(Layer.bVisible ? 1 : 0));
	Statement.SetBindingValueByName(TEXT(":sort_order"), Layer.SortOrder);
	Statement.SetBindingValueByName(TEXT(":id"), Layer.Id);
	return Statement.Execute();
}

bool FScenoLayerRepo::GetById(const FString& Id, FScenoLayer& OutLayer)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, name, visible, sort_order, revision FROM layer WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	const int64 Rows = Statement.Execute([&OutLayer](const FSQLitePreparedStatement& InStatement)
	{
		OutLayer.Id = ScenoRepo::ReadString(InStatement, TEXT("id"));
		OutLayer.ProjectId = ScenoRepo::ReadString(InStatement, TEXT("project_id"));
		OutLayer.Name = ScenoRepo::ReadString(InStatement, TEXT("name"));
		OutLayer.bVisible = ScenoRepo::ReadBool(InStatement, TEXT("visible"));
		OutLayer.SortOrder = ScenoRepo::ReadInt(InStatement, TEXT("sort_order"));
		OutLayer.Revision = ScenoRepo::ReadInt(InStatement, TEXT("revision"));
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
		TEXT("SELECT id, project_id, name, visible, sort_order, revision FROM layer ")
		TEXT("WHERE project_id = :project ORDER BY sort_order, name;"));
	if (!Statement.IsValid())
	{
		return Layers;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&Layers](const FSQLitePreparedStatement& InStatement)
	{
		FScenoLayer Layer;
		Layer.Id = ScenoRepo::ReadString(InStatement, TEXT("id"));
		Layer.ProjectId = ScenoRepo::ReadString(InStatement, TEXT("project_id"));
		Layer.Name = ScenoRepo::ReadString(InStatement, TEXT("name"));
		Layer.bVisible = ScenoRepo::ReadBool(InStatement, TEXT("visible"));
		Layer.SortOrder = ScenoRepo::ReadInt(InStatement, TEXT("sort_order"));
		Layer.Revision = ScenoRepo::ReadInt(InStatement, TEXT("revision"));
		Layers.Add(Layer);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Layers;
}
