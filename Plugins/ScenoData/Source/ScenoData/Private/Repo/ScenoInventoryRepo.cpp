// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoInventoryRepo.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoRepoInternal.h"

namespace
{
	void ReadItem(const FSQLitePreparedStatement& Statement, FScenoInventoryItem& OutItem)
	{
		OutItem.Id = ScenoRepo::ReadString(Statement, TEXT("id"));
		OutItem.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
		OutItem.TypeId = ScenoRepo::ReadString(Statement, TEXT("type_id"));
		OutItem.Quantity = ScenoRepo::ReadInt(Statement, TEXT("quantity"));
		OutItem.Owner = ScenoRepo::ReadString(Statement, TEXT("owner"));
		OutItem.DailyRate = ScenoRepo::ReadDouble(Statement, TEXT("daily_rate"));
		OutItem.Condition = ScenoRepo::ReadString(Statement, TEXT("condition"));
		OutItem.Revision = ScenoRepo::ReadInt(Statement, TEXT("revision"));
	}
}

bool FScenoInventoryRepo::Create(FScenoInventoryItem& InOutItem)
{
	if (InOutItem.ProjectId.IsEmpty())
	{
		return false;
	}

	if (InOutItem.Id.IsEmpty())
	{
		InOutItem.Id = ScenoRepo::NewId();
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO inventory_item (id, project_id, type_id, quantity, owner, daily_rate, condition) ")
		TEXT("VALUES (:id, :project, :type, :quantity, :owner, :rate, :condition);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), InOutItem.Id);
	Statement.SetBindingValueByName(TEXT(":project"), InOutItem.ProjectId);
	Statement.SetBindingValueByName(TEXT(":type"), InOutItem.TypeId);
	Statement.SetBindingValueByName(TEXT(":quantity"), InOutItem.Quantity);
	Statement.SetBindingValueByName(TEXT(":owner"), InOutItem.Owner);
	Statement.SetBindingValueByName(TEXT(":rate"), InOutItem.DailyRate);
	Statement.SetBindingValueByName(TEXT(":condition"), InOutItem.Condition);
	return Statement.Execute();
}

bool FScenoInventoryRepo::Update(const FScenoInventoryItem& Item)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE inventory_item SET type_id = :type, quantity = :quantity, owner = :owner, ")
		TEXT("daily_rate = :rate, condition = :condition, revision = revision + 1 WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":type"), Item.TypeId);
	Statement.SetBindingValueByName(TEXT(":quantity"), Item.Quantity);
	Statement.SetBindingValueByName(TEXT(":owner"), Item.Owner);
	Statement.SetBindingValueByName(TEXT(":rate"), Item.DailyRate);
	Statement.SetBindingValueByName(TEXT(":condition"), Item.Condition);
	Statement.SetBindingValueByName(TEXT(":id"), Item.Id);
	return Statement.Execute();
}

bool FScenoInventoryRepo::GetById(const FString& Id, FScenoInventoryItem& OutItem)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, type_id, quantity, owner, daily_rate, condition, revision ")
		TEXT("FROM inventory_item WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	const int64 Rows = Statement.Execute([&OutItem](const FSQLitePreparedStatement& InStatement)
	{
		ReadItem(InStatement, OutItem);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	return Rows == 1;
}

bool FScenoInventoryRepo::Delete(const FString& Id)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM inventory_item WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	return Statement.Execute();
}

int32 FScenoInventoryRepo::ListByProject(const FString& ProjectId, TArray<FScenoInventoryItem>& OutItems)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, type_id, quantity, owner, daily_rate, condition, revision ")
		TEXT("FROM inventory_item WHERE project_id = :project ORDER BY id;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&OutItems](const FSQLitePreparedStatement& InStatement)
	{
		FScenoInventoryItem Item;
		ReadItem(InStatement, Item);
		OutItems.Add(Item);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutItems.Num();
}
