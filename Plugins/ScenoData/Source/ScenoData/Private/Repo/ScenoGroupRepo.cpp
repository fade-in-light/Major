// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoGroupRepo.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoRepoInternal.h"

bool FScenoGroupRepo::Create(FScenoGroup& InOutGroup)
{
	if (InOutGroup.ProjectId.IsEmpty() || InOutGroup.Name.TrimStartAndEnd().IsEmpty())
	{
		return false;
	}

	if (InOutGroup.Id.IsEmpty())
	{
		InOutGroup.Id = ScenoRepo::NewId();
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO fixture_group (id, project_id, name, sort_order, revision) ")
		TEXT("VALUES (:id, :project, :name, :sort_order, 0);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), InOutGroup.Id);
	Statement.SetBindingValueByName(TEXT(":project"), InOutGroup.ProjectId);
	Statement.SetBindingValueByName(TEXT(":name"), InOutGroup.Name);
	Statement.SetBindingValueByName(TEXT(":sort_order"), InOutGroup.SortOrder);
	return Statement.Execute();
}

bool FScenoGroupRepo::Update(const FScenoGroup& Group)
{
	if (Group.Id.IsEmpty() || Group.Name.TrimStartAndEnd().IsEmpty())
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE fixture_group SET name = :name, sort_order = :sort_order, ")
		TEXT("revision = revision + 1 WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":name"), Group.Name);
	Statement.SetBindingValueByName(TEXT(":sort_order"), Group.SortOrder);
	Statement.SetBindingValueByName(TEXT(":id"), Group.Id);
	return Statement.Execute();
}

bool FScenoGroupRepo::GetById(const FString& Id, FScenoGroup& OutGroup)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, name, sort_order, revision FROM fixture_group WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	const int64 Rows = Statement.Execute([&OutGroup](const FSQLitePreparedStatement& InStatement)
	{
		OutGroup.Id = ScenoRepo::ReadString(InStatement, TEXT("id"));
		OutGroup.ProjectId = ScenoRepo::ReadString(InStatement, TEXT("project_id"));
		OutGroup.Name = ScenoRepo::ReadString(InStatement, TEXT("name"));
		OutGroup.SortOrder = ScenoRepo::ReadInt(InStatement, TEXT("sort_order"));
		OutGroup.Revision = ScenoRepo::ReadInt(InStatement, TEXT("revision"));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	return Rows == 1;
}

bool FScenoGroupRepo::Delete(const FString& Id)
{
	if (Id.IsEmpty())
	{
		return false;
	}

	// Les appartenances partent avec le groupe : sans cela, une fixture reutilisant le meme
	// identifiant heriterait d'une appartenance fantome.
	FSQLitePreparedStatement Members = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM fixture_group_member WHERE group_id = :id;"));
	if (!Members.IsValid())
	{
		return false;
	}
	Members.SetBindingValueByName(TEXT(":id"), Id);
	if (!Members.Execute())
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM fixture_group WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":id"), Id);
	return Statement.Execute();
}

TArray<FScenoGroup> FScenoGroupRepo::ListByProject(const FString& ProjectId)
{
	TArray<FScenoGroup> Groups;
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, name, sort_order, revision FROM fixture_group ")
		TEXT("WHERE project_id = :project ORDER BY sort_order, name;"));
	if (!Statement.IsValid())
	{
		return Groups;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&Groups](const FSQLitePreparedStatement& InStatement)
	{
		FScenoGroup Group;
		Group.Id = ScenoRepo::ReadString(InStatement, TEXT("id"));
		Group.ProjectId = ScenoRepo::ReadString(InStatement, TEXT("project_id"));
		Group.Name = ScenoRepo::ReadString(InStatement, TEXT("name"));
		Group.SortOrder = ScenoRepo::ReadInt(InStatement, TEXT("sort_order"));
		Group.Revision = ScenoRepo::ReadInt(InStatement, TEXT("revision"));
		Groups.Add(Group);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Groups;
}

bool FScenoGroupRepo::AddMember(const FString& GroupId, const FString& FixtureId)
{
	if (GroupId.IsEmpty() || FixtureId.IsEmpty())
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT OR IGNORE INTO fixture_group_member (group_id, fixture_id) ")
		TEXT("VALUES (:group, :fixture);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":group"), GroupId);
	Statement.SetBindingValueByName(TEXT(":fixture"), FixtureId);
	return Statement.Execute();
}

bool FScenoGroupRepo::RemoveMember(const FString& GroupId, const FString& FixtureId)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM fixture_group_member WHERE group_id = :group AND fixture_id = :fixture;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":group"), GroupId);
	Statement.SetBindingValueByName(TEXT(":fixture"), FixtureId);
	return Statement.Execute();
}

bool FScenoGroupRepo::IsMember(const FString& GroupId, const FString& FixtureId)
{
	if (GroupId.IsEmpty() || FixtureId.IsEmpty())
	{
		return false;
	}

	int32 Count = 0;
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT COUNT(*) FROM fixture_group_member WHERE group_id = :group AND fixture_id = :fixture;"));
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":group"), GroupId);
	Statement.SetBindingValueByName(TEXT(":fixture"), FixtureId);
	Statement.Execute([&Count](const FSQLitePreparedStatement& InStatement)
	{
		InStatement.GetColumnValueByIndex(0, Count);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Count > 0;
}

TArray<FString> FScenoGroupRepo::ListMembers(const FString& GroupId)
{
	TArray<FString> Members;
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT fixture_id FROM fixture_group_member WHERE group_id = :group ORDER BY fixture_id;"));
	if (!Statement.IsValid())
	{
		return Members;
	}

	Statement.SetBindingValueByName(TEXT(":group"), GroupId);
	Statement.Execute([&Members](const FSQLitePreparedStatement& InStatement)
	{
		Members.Add(ScenoRepo::ReadString(InStatement, TEXT("fixture_id")));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Members;
}

int32 FScenoGroupRepo::CountMembers(const FString& GroupId)
{
	int32 Count = 0;
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT COUNT(*) FROM fixture_group_member WHERE group_id = :group;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":group"), GroupId);
	Statement.Execute([&Count](const FSQLitePreparedStatement& InStatement)
	{
		InStatement.GetColumnValueByIndex(0, Count);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Count;
}

int32 FScenoGroupRepo::RemoveMembershipsForFixture(const FString& FixtureId)
{
	if (FixtureId.IsEmpty())
	{
		return 0;
	}

	int32 Before = 0;
	FSQLitePreparedStatement Count = Database.GetHandle().PrepareStatement(
		TEXT("SELECT COUNT(*) FROM fixture_group_member WHERE fixture_id = :fixture;"));
	if (!Count.IsValid())
	{
		return 0;
	}
	Count.SetBindingValueByName(TEXT(":fixture"), FixtureId);
	Count.Execute([&Before](const FSQLitePreparedStatement& InStatement)
	{
		InStatement.GetColumnValueByIndex(0, Before);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM fixture_group_member WHERE fixture_id = :fixture;"));
	if (!Statement.IsValid())
	{
		return 0;
	}
	Statement.SetBindingValueByName(TEXT(":fixture"), FixtureId);
	return Statement.Execute() ? Before : 0;
}
