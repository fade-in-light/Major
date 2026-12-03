// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoChecklistRepo.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoRepoInternal.h"

namespace
{
	int64 ReadChecklistInt64(const FSQLitePreparedStatement& Statement, const TCHAR* Column)
	{
		int64 Value = 0;
		Statement.GetColumnValueByName(Column, Value);
		return Value;
	}

	void ReadRun(const FSQLitePreparedStatement& Statement, FScenoChecklistRun& OutRun)
	{
		OutRun.Id = ScenoRepo::ReadString(Statement, TEXT("id"));
		OutRun.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
		OutRun.Revision = ScenoRepo::ReadInt(Statement, TEXT("revision"));
		OutRun.Title = ScenoRepo::ReadString(Statement, TEXT("title"));
		OutRun.Author = ScenoRepo::ReadString(Statement, TEXT("author"));
		OutRun.CreatedAt = ReadChecklistInt64(Statement, TEXT("created_at"));
		OutRun.SealedAt = ReadChecklistInt64(Statement, TEXT("sealed_at"));
		OutRun.SealedBy = ScenoRepo::ReadString(Statement, TEXT("sealed_by"));
		OutRun.Note = ScenoRepo::ReadString(Statement, TEXT("note"));
	}

	void ReadItem(const FSQLitePreparedStatement& Statement, FScenoChecklistItem& OutItem)
	{
		OutItem.Id = ScenoRepo::ReadString(Statement, TEXT("id"));
		OutItem.Position = ScenoRepo::ReadInt(Statement, TEXT("position"));
		OutItem.Section = ScenoRepo::ReadString(Statement, TEXT("section"));
		OutItem.Label = ScenoRepo::ReadString(Statement, TEXT("label"));
		OutItem.RuleId = ScenoRepo::ReadString(Statement, TEXT("rule_id"));
		OutItem.bBlocking = ScenoRepo::ReadBool(Statement, TEXT("blocking"));
		OutItem.State = static_cast<EScenoChecklistItemState>(
			ScenoRepo::ReadInt(Statement, TEXT("state")));
		OutItem.Note = ScenoRepo::ReadString(Statement, TEXT("note"));
		OutItem.Author = ScenoRepo::ReadString(Statement, TEXT("author"));
		OutItem.UpdatedAt = ReadChecklistInt64(Statement, TEXT("updated_at"));
	}

	bool WriteItem(FScenoDatabase& Database, const FString& RunId, FScenoChecklistItem& InOutItem,
		const FString& RunInsertId, bool bInsert)
	{
		if (InOutItem.Id.IsEmpty())
		{
			InOutItem.Id = ScenoRepo::NewId();
		}

		const TCHAR* Sql = bInsert
			? TEXT("INSERT INTO checklist_item (id, run_id, position, section, label, rule_id, ") TEXT("blocking, state, note, author, updated_at) ")
			  TEXT("VALUES (:id, :run, :position, :section, :label, :rule, :blocking, :state, :note, :author, :updated);")
			: TEXT("UPDATE checklist_item SET position = :position, section = :section, label = :label, ")
			  TEXT("rule_id = :rule, blocking = :blocking, state = :state, note = :note, author = :author, ")
			  TEXT("updated_at = :updated WHERE id = :id AND run_id = :run;");

		FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(Sql);
		if (!Statement.IsValid())
		{
			return false;
		}

		Statement.SetBindingValueByName(TEXT(":id"), InOutItem.Id);
		Statement.SetBindingValueByName(TEXT(":run"), RunId.IsEmpty() ? RunInsertId : RunId);
		Statement.SetBindingValueByName(TEXT(":position"), InOutItem.Position);
		Statement.SetBindingValueByName(TEXT(":section"), InOutItem.Section);
		Statement.SetBindingValueByName(TEXT(":label"), InOutItem.Label);
		Statement.SetBindingValueByName(TEXT(":rule"), InOutItem.RuleId);
		Statement.SetBindingValueByName(TEXT(":blocking"), InOutItem.bBlocking ? 1 : 0);
		Statement.SetBindingValueByName(TEXT(":state"), static_cast<int32>(InOutItem.State));
		Statement.SetBindingValueByName(TEXT(":note"), InOutItem.Note);
		Statement.SetBindingValueByName(TEXT(":author"), InOutItem.Author);
		Statement.SetBindingValueByName(TEXT(":updated"), InOutItem.UpdatedAt);
		return Statement.Execute();
	}
}

bool FScenoChecklistRepo::Create(FScenoChecklistRun& InOutRun)
{
	if (InOutRun.ProjectId.IsEmpty() || InOutRun.Items.Num() == 0)
	{
		return false;
	}

	if (InOutRun.Id.IsEmpty())
	{
		InOutRun.Id = ScenoRepo::NewId();
	}
	// La revision est toujours la prochaine libre du projet : deux brouillons ne peuvent pas
	// porter le meme numero, et une correction apres signature cree la suivante.
	InOutRun.Revision = FMath::Max(1, NextRevision(InOutRun.ProjectId));
	if (InOutRun.CreatedAt <= 0)
	{
		InOutRun.CreatedAt = ScenoRepo::NowUnix();
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO checklist_run (id, project_id, revision, title, author, created_at, ")
		TEXT("sealed_at, sealed_by, note) ")
		TEXT("VALUES (:id, :project, :revision, :title, :author, :created, :sealed_at, :sealed_by, :note);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), InOutRun.Id);
	Statement.SetBindingValueByName(TEXT(":project"), InOutRun.ProjectId);
	Statement.SetBindingValueByName(TEXT(":revision"), InOutRun.Revision);
	Statement.SetBindingValueByName(TEXT(":title"), InOutRun.Title);
	Statement.SetBindingValueByName(TEXT(":author"), InOutRun.Author);
	Statement.SetBindingValueByName(TEXT(":created"), InOutRun.CreatedAt);
	Statement.SetBindingValueByName(TEXT(":sealed_at"), InOutRun.SealedAt);
	Statement.SetBindingValueByName(TEXT(":sealed_by"), InOutRun.SealedBy);
	Statement.SetBindingValueByName(TEXT(":note"), InOutRun.Note);
	if (!Statement.Execute())
	{
		return false;
	}

	for (int32 Index = 0; Index < InOutRun.Items.Num(); ++Index)
	{
		InOutRun.Items[Index].Position = Index;
		if (!WriteItem(Database, InOutRun.Id, InOutRun.Items[Index], InOutRun.Id, true))
		{
			return false;
		}
	}

	return true;
}

bool FScenoChecklistRepo::Load(const FString& RunId, FScenoChecklistRun& OutRun)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, revision, title, author, created_at, sealed_at, sealed_by, note ")
		TEXT("FROM checklist_run WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), RunId);
	OutRun = FScenoChecklistRun();
	int64 Rows = Statement.Execute([&OutRun](const FSQLitePreparedStatement& InStatement)
	{
		ReadRun(InStatement, OutRun);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	if (Rows <= 0)
	{
		return false;
	}

	FSQLitePreparedStatement Items = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, position, section, label, rule_id, blocking, state, note, author, updated_at ")
		TEXT("FROM checklist_item WHERE run_id = :run ORDER BY position ASC;"));
	if (!Items.IsValid())
	{
		return false;
	}

	Items.SetBindingValueByName(TEXT(":run"), RunId);
	Items.Execute([&OutRun](const FSQLitePreparedStatement& InStatement)
	{
		FScenoChecklistItem& Item = OutRun.Items.AddDefaulted_GetRef();
		ReadItem(InStatement, Item);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return true;
}

bool FScenoChecklistRepo::LoadLatest(const FString& ProjectId, FScenoChecklistRun& OutRun)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id FROM checklist_run WHERE project_id = :project ORDER BY revision DESC LIMIT 1;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	FString RunId;
	Statement.Execute([&RunId](const FSQLitePreparedStatement& InStatement)
	{
		RunId = ScenoRepo::ReadString(InStatement, TEXT("id"));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return RunId.IsEmpty() ? false : Load(RunId, OutRun);
}

bool FScenoChecklistRepo::UpdateItem(FString& OutError, const FString& RunId,
	const FScenoChecklistItem& Item)
{
	OutError.Reset();

	FScenoChecklistRun Run;
	if (!Load(RunId, Run))
	{
		OutError = TEXT("checklist introuvable");
		return false;
	}
	if (Run.IsSealed())
	{
		OutError = TEXT("checklist signee : etat fige, creer une nouvelle revision");
		return false;
	}

	FScenoChecklistItem Copy = Item;
	return WriteItem(Database, RunId, Copy, RunId, false);
}

bool FScenoChecklistRepo::SealRun(const FString& RunId, const FString& SealedBy, int64 SealedAt)
{
	FScenoChecklistRun Run;
	if (!Load(RunId, Run) || Run.IsSealed() || SealedBy.IsEmpty())
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE checklist_run SET sealed_at = :sealed_at, sealed_by = :sealed_by WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":sealed_at"), SealedAt);
	Statement.SetBindingValueByName(TEXT(":sealed_by"), SealedBy);
	Statement.SetBindingValueByName(TEXT(":id"), RunId);
	return Statement.Execute();
}

int32 FScenoChecklistRepo::NextRevision(const FString& ProjectId)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT COALESCE(MAX(revision), 0) AS last_revision FROM checklist_run WHERE project_id = :project;"));
	if (!Statement.IsValid())
	{
		return 1;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	int32 Last = 0;
	Statement.Execute([&Last](const FSQLitePreparedStatement& InStatement)
	{
		Last = ScenoRepo::ReadInt(InStatement, TEXT("last_revision"));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Last + 1;
}

int32 FScenoChecklistRepo::ListRuns(const FString& ProjectId, TArray<FString>& OutRunIds)
{
	OutRunIds.Reset();
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id FROM checklist_run WHERE project_id = :project ORDER BY revision DESC;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&OutRunIds](const FSQLitePreparedStatement& InStatement)
	{
		OutRunIds.Add(ScenoRepo::ReadString(InStatement, TEXT("id")));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutRunIds.Num();
}
