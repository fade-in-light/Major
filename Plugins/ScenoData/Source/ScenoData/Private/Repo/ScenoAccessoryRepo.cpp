// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoAccessoryRepo.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoRepoInternal.h"

namespace
{
	void ReadAccessory(const FSQLitePreparedStatement& Statement, FScenoAccessory& OutAccessory)
	{
		OutAccessory.Id = ScenoRepo::ReadString(Statement, TEXT("id"));
		OutAccessory.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
		ScenoAccessoryKinds::FromString(ScenoRepo::ReadString(Statement, TEXT("kind")),
			OutAccessory.Kind);
		OutAccessory.Name = ScenoRepo::ReadString(Statement, TEXT("name"));
		OutAccessory.Reference = ScenoRepo::ReadString(Statement, TEXT("reference"));
		OutAccessory.Transmission = ScenoRepo::ReadDouble(Statement, TEXT("transmission"));
		OutAccessory.MiredShift = ScenoRepo::ReadDouble(Statement, TEXT("mired_shift"));
		OutAccessory.AngleDegrees = ScenoRepo::ReadDouble(Statement, TEXT("angle_degrees"));
		OutAccessory.Image = ScenoRepo::ReadString(Statement, TEXT("image"));
		OutAccessory.Revision = ScenoRepo::ReadInt(Statement, TEXT("revision"));
	}
}

bool FScenoAccessoryRepo::Create(FScenoAccessory& InOutAccessory)
{
	if (InOutAccessory.ProjectId.IsEmpty() || InOutAccessory.Name.TrimStartAndEnd().IsEmpty())
	{
		return false;
	}

	if (InOutAccessory.Id.IsEmpty())
	{
		InOutAccessory.Id = ScenoRepo::NewId();
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO accessory (id, project_id, kind, name, reference, transmission, ")
		TEXT("mired_shift, angle_degrees, image, revision) ")
		TEXT("VALUES (:id, :project, :kind, :name, :reference, :transmission, :mired, :angle, ")
		TEXT(":image, 0);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), InOutAccessory.Id);
	Statement.SetBindingValueByName(TEXT(":project"), InOutAccessory.ProjectId);
	Statement.SetBindingValueByName(TEXT(":kind"),
		FString(ScenoAccessoryKinds::ToString(InOutAccessory.Kind)));
	Statement.SetBindingValueByName(TEXT(":name"), InOutAccessory.Name);
	Statement.SetBindingValueByName(TEXT(":reference"), InOutAccessory.Reference);
	Statement.SetBindingValueByName(TEXT(":transmission"), InOutAccessory.Transmission);
	Statement.SetBindingValueByName(TEXT(":mired"), InOutAccessory.MiredShift);
	Statement.SetBindingValueByName(TEXT(":angle"), InOutAccessory.AngleDegrees);
	Statement.SetBindingValueByName(TEXT(":image"), InOutAccessory.Image);
	return Statement.Execute();
}

bool FScenoAccessoryRepo::Update(const FScenoAccessory& Accessory)
{
	if (Accessory.Id.IsEmpty() || Accessory.Name.TrimStartAndEnd().IsEmpty())
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE accessory SET kind = :kind, name = :name, reference = :reference, ")
		TEXT("transmission = :transmission, mired_shift = :mired, angle_degrees = :angle, ")
		TEXT("image = :image, revision = revision + 1 WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":kind"),
		FString(ScenoAccessoryKinds::ToString(Accessory.Kind)));
	Statement.SetBindingValueByName(TEXT(":name"), Accessory.Name);
	Statement.SetBindingValueByName(TEXT(":reference"), Accessory.Reference);
	Statement.SetBindingValueByName(TEXT(":transmission"), Accessory.Transmission);
	Statement.SetBindingValueByName(TEXT(":mired"), Accessory.MiredShift);
	Statement.SetBindingValueByName(TEXT(":angle"), Accessory.AngleDegrees);
	Statement.SetBindingValueByName(TEXT(":image"), Accessory.Image);
	Statement.SetBindingValueByName(TEXT(":id"), Accessory.Id);
	return Statement.Execute();
}

bool FScenoAccessoryRepo::GetById(const FString& Id, FScenoAccessory& OutAccessory)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, kind, name, reference, transmission, mired_shift, ")
		TEXT("angle_degrees, image, revision FROM accessory WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	const int64 Rows = Statement.Execute([&OutAccessory](const FSQLitePreparedStatement& Row)
	{
		ReadAccessory(Row, OutAccessory);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Rows == 1;
}

bool FScenoAccessoryRepo::Delete(const FString& Id)
{
	if (Id.IsEmpty())
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM accessory WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":id"), Id);
	return Statement.Execute();
}

TArray<FScenoAccessory> FScenoAccessoryRepo::ListByProject(const FString& ProjectId)
{
	TArray<FScenoAccessory> Accessories;
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, kind, name, reference, transmission, mired_shift, ")
		TEXT("angle_degrees, image, revision FROM accessory WHERE project_id = :project ")
		TEXT("ORDER BY kind, name;"));
	if (!Statement.IsValid())
	{
		return Accessories;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&Accessories](const FSQLitePreparedStatement& Row)
	{
		FScenoAccessory Accessory;
		ReadAccessory(Row, Accessory);
		Accessories.Add(Accessory);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Accessories;
}

bool FScenoAccessoryRepo::GetFixtureSlot(const FString& FixtureId, int32 Slot, FString& OutAccessoryId)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT accessory_id FROM fixture_accessory WHERE fixture_id = :fixture AND slot = :slot;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":fixture"), FixtureId);
	Statement.SetBindingValueByName(TEXT(":slot"), Slot);
	const int64 Rows = Statement.Execute([&OutAccessoryId](const FSQLitePreparedStatement& Row)
	{
		OutAccessoryId = ScenoRepo::ReadString(Row, TEXT("accessory_id"));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Rows == 1;
}

bool FScenoAccessoryRepo::SetFixtureSlot(const FString& FixtureId, int32 Slot, const FString& AccessoryId)
{
	if (FixtureId.IsEmpty() || AccessoryId.IsEmpty() || Slot < 1 || Slot > NumSlots)
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT OR REPLACE INTO fixture_accessory (fixture_id, slot, accessory_id) ")
		TEXT("VALUES (:fixture, :slot, :accessory);"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":fixture"), FixtureId);
	Statement.SetBindingValueByName(TEXT(":slot"), Slot);
	Statement.SetBindingValueByName(TEXT(":accessory"), AccessoryId);
	return Statement.Execute();
}

bool FScenoAccessoryRepo::ClearFixtureSlot(const FString& FixtureId, int32 Slot)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM fixture_accessory WHERE fixture_id = :fixture AND slot = :slot;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":fixture"), FixtureId);
	Statement.SetBindingValueByName(TEXT(":slot"), Slot);
	return Statement.Execute();
}

TArray<FScenoAccessory> FScenoAccessoryRepo::ListForFixture(const FString& FixtureId)
{
	TArray<FScenoAccessory> Accessories;
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT a.id, a.project_id, a.kind, a.name, a.reference, a.transmission, ")
		TEXT("a.mired_shift, a.angle_degrees, a.image, a.revision FROM fixture_accessory f ")
		TEXT("JOIN accessory a ON a.id = f.accessory_id WHERE f.fixture_id = :fixture ")
		TEXT("ORDER BY f.slot;"));
	if (!Statement.IsValid())
	{
		return Accessories;
	}

	Statement.SetBindingValueByName(TEXT(":fixture"), FixtureId);
	Statement.Execute([&Accessories](const FSQLitePreparedStatement& Row)
	{
		FScenoAccessory Accessory;
		ReadAccessory(Row, Accessory);
		Accessories.Add(Accessory);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Accessories;
}

int32 FScenoAccessoryRepo::CountFixtureUses(const FString& AccessoryId)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT COUNT(*) AS uses FROM fixture_accessory WHERE accessory_id = :accessory;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":accessory"), AccessoryId);
	int32 Uses = 0;
	Statement.Execute([&Uses](const FSQLitePreparedStatement& Row)
	{
		Uses = ScenoRepo::ReadInt(Row, TEXT("uses"));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Uses;
}
