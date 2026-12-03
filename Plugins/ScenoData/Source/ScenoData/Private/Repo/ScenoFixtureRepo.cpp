// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoFixtureRepo.h"

#include "Db/ScenoDatabase.h"
#include "Db/ScenoTransaction.h"
#include "Repo/ScenoRepoInternal.h"
#include "ScenoUnits.h"

namespace
{
	const TCHAR* InsertFixtureSql =
		TEXT("INSERT INTO fixture (id, project_id, layer_id, type_id, dmx_mode, universe, address, ")
		TEXT("pos_x, pos_y, pos_z, rot_pitch, rot_yaw, rot_roll, circuit_id, meta_json) ")
		TEXT("VALUES (:id, :project, :layer, :type, :mode, :universe, :address, ")
		TEXT(":px, :py, :pz, :pitch, :yaw, :roll, :circuit, :meta);");

	const TCHAR* UpdateFixtureSql =
		TEXT("UPDATE fixture SET layer_id = :layer, type_id = :type, dmx_mode = :mode, ")
		TEXT("universe = :universe, address = :address, pos_x = :px, pos_y = :py, pos_z = :pz, ")
		TEXT("rot_pitch = :pitch, rot_yaw = :yaw, rot_roll = :roll, circuit_id = :circuit, ")
		TEXT("meta_json = :meta, revision = revision + 1 WHERE id = :id;");

	const TCHAR* UpdateFixtureOptimisticSql =
		TEXT("UPDATE fixture SET layer_id = :layer, type_id = :type, dmx_mode = :mode, ")
		TEXT("universe = :universe, address = :address, pos_x = :px, pos_y = :py, pos_z = :pz, ")
		TEXT("rot_pitch = :pitch, rot_yaw = :yaw, rot_roll = :roll, circuit_id = :circuit, ")
		TEXT("meta_json = :meta, revision = revision + 1 WHERE id = :id AND revision = :revision;");

	const TCHAR* SelectFixtureColumns =
		TEXT("SELECT id, project_id, layer_id, type_id, dmx_mode, universe, address, ")
		TEXT("pos_x, pos_y, pos_z, rot_pitch, rot_yaw, rot_roll, circuit_id, meta_json, revision FROM fixture");

	FScenoFixtureTypeRow ReadTypeRow(const FSQLitePreparedStatement& Statement)
	{
		FScenoFixtureTypeRow Type;
		Type.Id = ScenoRepo::ReadString(Statement, TEXT("id"));
		Type.Name = ScenoRepo::ReadString(Statement, TEXT("name"));
		Type.Manufacturer = ScenoRepo::ReadString(Statement, TEXT("manufacturer"));
		Type.Category = ScenoRepo::ReadString(Statement, TEXT("category"));
		Statement.GetColumnValueByName(TEXT("gdtf_blob"), Type.GdtfBlob);
		Type.Footprint = ScenoRepo::ReadInt(Statement, TEXT("footprint"));
		Type.ModesJson = ScenoRepo::ReadString(Statement, TEXT("modes_json"));
		Type.WidthCm = ScenoRepo::ReadDouble(Statement, TEXT("width_cm"));
		Type.HeightCm = ScenoRepo::ReadDouble(Statement, TEXT("height_cm"));
		Type.DepthCm = ScenoRepo::ReadDouble(Statement, TEXT("depth_cm"));
		Type.WeightKg = ScenoRepo::ReadDouble(Statement, TEXT("weight_kg"));
		Type.PowerWatts = ScenoRepo::ReadDouble(Statement, TEXT("power_watts"));
		Type.Connectors = ScenoRepo::ReadString(Statement, TEXT("connectors"));
		return Type;
	}
}

void FScenoFixtureRepo::BindFixture(FSQLitePreparedStatement& Statement, const FScenoFixture& Fixture)
{
	Statement.SetBindingValueByName(TEXT(":id"), Fixture.Id);
	Statement.SetBindingValueByName(TEXT(":project"), Fixture.ProjectId);
	Statement.SetBindingValueByName(TEXT(":layer"), Fixture.LayerId);
	Statement.SetBindingValueByName(TEXT(":type"), Fixture.TypeId);
	Statement.SetBindingValueByName(TEXT(":mode"), Fixture.DmxMode);
	Statement.SetBindingValueByName(TEXT(":universe"), Fixture.Universe);
	Statement.SetBindingValueByName(TEXT(":address"), Fixture.Address);
	// La base stocke des metres metier, l'acteur des centimetres Unreal : la
	// conversion se fait ici, a la frontiere de la persistance (E02).
	Statement.SetBindingValueByName(TEXT(":px"), ScenoUnits::FromUe(Fixture.Location.X));
	Statement.SetBindingValueByName(TEXT(":py"), ScenoUnits::FromUe(Fixture.Location.Y));
	Statement.SetBindingValueByName(TEXT(":pz"), ScenoUnits::FromUe(Fixture.Location.Z));
	Statement.SetBindingValueByName(TEXT(":pitch"), Fixture.Rotation.Pitch);
	Statement.SetBindingValueByName(TEXT(":yaw"), Fixture.Rotation.Yaw);
	Statement.SetBindingValueByName(TEXT(":roll"), Fixture.Rotation.Roll);
	Statement.SetBindingValueByName(TEXT(":circuit"), Fixture.CircuitId);
	Statement.SetBindingValueByName(TEXT(":meta"), Fixture.MetaJson);
}

FScenoFixture FScenoFixtureRepo::ReadFixture(const FSQLitePreparedStatement& Statement)
{
	FScenoFixture Fixture;
	Fixture.Id = ScenoRepo::ReadString(Statement, TEXT("id"));
	Fixture.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
	Fixture.LayerId = ScenoRepo::ReadString(Statement, TEXT("layer_id"));
	Fixture.TypeId = ScenoRepo::ReadString(Statement, TEXT("type_id"));
	Fixture.DmxMode = ScenoRepo::ReadString(Statement, TEXT("dmx_mode"));
	Fixture.Universe = ScenoRepo::ReadInt(Statement, TEXT("universe"));
	Fixture.Address = ScenoRepo::ReadInt(Statement, TEXT("address"));
	// Metres en base -> centimetres Unreal (E02).
	Fixture.Location = FVector(
		ScenoUnits::ToUe(ScenoRepo::ReadFloat(Statement, TEXT("pos_x"))),
		ScenoUnits::ToUe(ScenoRepo::ReadFloat(Statement, TEXT("pos_y"))),
		ScenoUnits::ToUe(ScenoRepo::ReadFloat(Statement, TEXT("pos_z"))));
	Fixture.Rotation = FRotator(
		ScenoRepo::ReadFloat(Statement, TEXT("rot_pitch")),
		ScenoRepo::ReadFloat(Statement, TEXT("rot_yaw")),
		ScenoRepo::ReadFloat(Statement, TEXT("rot_roll")));
	Fixture.CircuitId = ScenoRepo::ReadString(Statement, TEXT("circuit_id"));
	Fixture.MetaJson = ScenoRepo::ReadString(Statement, TEXT("meta_json"));
	Fixture.Revision = ScenoRepo::ReadInt(Statement, TEXT("revision"));
	return Fixture;
}

bool FScenoFixtureRepo::Insert(FScenoFixture& InOutFixture)
{
	if (InOutFixture.ProjectId.IsEmpty())
	{
		return false;
	}

	if (InOutFixture.Id.IsEmpty())
	{
		InOutFixture.Id = ScenoRepo::NewId();
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(InsertFixtureSql);
	if (!Statement.IsValid())
	{
		return false;
	}

	BindFixture(Statement, InOutFixture);
	return Statement.Execute();
}

bool FScenoFixtureRepo::InsertBatch(TArray<FScenoFixture>& InOutFixtures, int32& OutInserted)
{
	OutInserted = 0;

	FScenoTransaction Transaction(Database);
	if (!Transaction.IsActive())
	{
		return false;
	}

	// Une seule requete preparee et une seule transaction pour tout l'import.
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(InsertFixtureSql);
	if (!Statement.IsValid())
	{
		Transaction.Rollback();
		return false;
	}

	for (FScenoFixture& Fixture : InOutFixtures)
	{
		if (Fixture.ProjectId.IsEmpty())
		{
			Transaction.Rollback();
			OutInserted = 0;
			return false;
		}

		if (Fixture.Id.IsEmpty())
		{
			Fixture.Id = ScenoRepo::NewId();
		}

		BindFixture(Statement, Fixture);
		if (!Statement.Execute())
		{
			Transaction.Rollback();
			OutInserted = 0;
			return false;
		}
		++OutInserted;
	}

	if (!Transaction.Commit())
	{
		OutInserted = 0;
		return false;
	}
	return true;
}

bool FScenoFixtureRepo::Update(const FScenoFixture& Fixture)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(UpdateFixtureSql);
	if (!Statement.IsValid())
	{
		return false;
	}

	BindFixture(Statement, Fixture);
	return Statement.Execute();
}

EScenoWriteResult FScenoFixtureRepo::UpdateOptimistic(const FScenoFixture& Fixture, int32& OutRevision)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(UpdateFixtureOptimisticSql);
	if (!Statement.IsValid())
	{
		return EScenoWriteResult::Error;
	}

	BindFixture(Statement, Fixture);
	Statement.SetBindingValueByName(TEXT(":revision"), Fixture.Revision);
	if (!Statement.Execute())
	{
		return EScenoWriteResult::Error;
	}

	int32 Changed = 0;
	Database.GetHandle().Execute(TEXT("SELECT changes();"),
		[&Changed](const FSQLitePreparedStatement& InStatement)
		{
			InStatement.GetColumnValueByIndex(0, Changed);
			return ESQLitePreparedStatementExecuteRowResult::Continue;
		});

	if (Changed == 1)
	{
		OutRevision = Fixture.Revision + 1;
		return EScenoWriteResult::Ok;
	}

	// Aucune ligne : soit la fixture existe avec une autre revision (conflit), soit elle a disparu.
	OutRevision = Fixture.Revision;
	FScenoFixture Existing;
	return GetById(Fixture.Id, Existing) ? EScenoWriteResult::Conflict : EScenoWriteResult::NotFound;
}

int32 FScenoFixtureRepo::CountAtAddressInProject(const FString& ProjectId, int32 Universe, int32 Address,
	const FString& ExcludeFixtureId)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT COUNT(*) FROM fixture WHERE project_id = :project AND universe = :universe ")
		TEXT("AND address = :address AND id <> :exclude;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	int32 Count = 0;
	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.SetBindingValueByName(TEXT(":universe"), Universe);
	Statement.SetBindingValueByName(TEXT(":address"), Address);
	Statement.SetBindingValueByName(TEXT(":exclude"), ExcludeFixtureId);
	Statement.Execute([&Count](const FSQLitePreparedStatement& InStatement)
	{
		InStatement.GetColumnValueByIndex(0, Count);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Count;
}

bool FScenoFixtureRepo::GetById(const FString& Id, FScenoFixture& OutFixture)
{
	const FString Sql = FString::Printf(TEXT("%s WHERE id = :id;"), SelectFixtureColumns);
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(*Sql);
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	const int64 Rows = Statement.Execute([&OutFixture](const FSQLitePreparedStatement& InStatement)
	{
		OutFixture = ReadFixture(InStatement);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	return Rows == 1;
}

bool FScenoFixtureRepo::Delete(const FString& Id)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM fixture WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	return Statement.Execute();
}

int32 FScenoFixtureRepo::ListByProject(const FString& ProjectId, TArray<FScenoFixture>& OutFixtures)
{
	const FString Sql = FString::Printf(TEXT("%s WHERE project_id = :project ORDER BY universe, address;"),
		SelectFixtureColumns);
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(*Sql);
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&OutFixtures](const FSQLitePreparedStatement& InStatement)
	{
		OutFixtures.Add(ReadFixture(InStatement));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutFixtures.Num();
}

int32 FScenoFixtureRepo::ListByLayer(const FString& LayerId, TArray<FScenoFixture>& OutFixtures)
{
	const FString Sql = FString::Printf(TEXT("%s WHERE layer_id = :layer ORDER BY address;"),
		SelectFixtureColumns);
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(*Sql);
	if (!Statement.IsValid())
	{
		return 0;
	}

	Statement.SetBindingValueByName(TEXT(":layer"), LayerId);
	Statement.Execute([&OutFixtures](const FSQLitePreparedStatement& InStatement)
	{
		OutFixtures.Add(ReadFixture(InStatement));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutFixtures.Num();
}

int32 FScenoFixtureRepo::CountByProject(const FString& ProjectId)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT COUNT(*) FROM fixture WHERE project_id = :project;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	int32 Count = 0;
	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&Count](const FSQLitePreparedStatement& InStatement)
	{
		InStatement.GetColumnValueByIndex(0, Count);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Count;
}

int32 FScenoFixtureRepo::CountAtAddress(int32 Universe, int32 Address)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT COUNT(*) FROM fixture WHERE universe = :universe AND address = :address;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	int32 Count = 0;
	Statement.SetBindingValueByName(TEXT(":universe"), Universe);
	Statement.SetBindingValueByName(TEXT(":address"), Address);
	Statement.Execute([&Count](const FSQLitePreparedStatement& InStatement)
	{
		InStatement.GetColumnValueByIndex(0, Count);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Count;
}

bool FScenoFixtureRepo::UpsertType(const FScenoFixtureTypeRow& Type)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("INSERT INTO fixture_type (id, name, manufacturer, category, gdtf_blob, footprint, ")
		TEXT("modes_json, width_cm, height_cm, depth_cm, weight_kg, power_watts, connectors) ")
		TEXT("VALUES (:id, :name, :manufacturer, :category, :gdtf, :footprint, :modes, ")
		TEXT(":width, :height, :depth, :weight, :power, :connectors) ")
		TEXT("ON CONFLICT(id) DO UPDATE SET name = :name, manufacturer = :manufacturer, ")
		TEXT("category = :category, gdtf_blob = :gdtf, footprint = :footprint, modes_json = :modes, ")
		TEXT("width_cm = :width, height_cm = :height, depth_cm = :depth, weight_kg = :weight, ")
		TEXT("power_watts = :power, connectors = :connectors;"));
	if (!Statement.IsValid() || Type.Id.IsEmpty())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Type.Id);
	Statement.SetBindingValueByName(TEXT(":name"), Type.Name);
	Statement.SetBindingValueByName(TEXT(":manufacturer"), Type.Manufacturer);
	Statement.SetBindingValueByName(TEXT(":category"), Type.Category);
	if (Type.GdtfBlob.Num() > 0)
	{
		Statement.SetBindingValueByName(TEXT(":gdtf"),
			static_cast<const void*>(Type.GdtfBlob.GetData()), Type.GdtfBlob.Num());
	}
	else
	{
		Statement.SetBindingValueByName(TEXT(":gdtf"));
	}
	Statement.SetBindingValueByName(TEXT(":footprint"), Type.Footprint);
	Statement.SetBindingValueByName(TEXT(":modes"), Type.ModesJson);
	Statement.SetBindingValueByName(TEXT(":width"), Type.WidthCm);
	Statement.SetBindingValueByName(TEXT(":height"), Type.HeightCm);
	Statement.SetBindingValueByName(TEXT(":depth"), Type.DepthCm);
	Statement.SetBindingValueByName(TEXT(":weight"), Type.WeightKg);
	Statement.SetBindingValueByName(TEXT(":power"), Type.PowerWatts);
	Statement.SetBindingValueByName(TEXT(":connectors"), Type.Connectors);
	return Statement.Execute();
}

bool FScenoFixtureRepo::GetType(const FString& Id, FScenoFixtureTypeRow& OutType)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, name, manufacturer, category, gdtf_blob, footprint, modes_json, ")
		TEXT("width_cm, height_cm, depth_cm, weight_kg, power_watts, connectors ")
		TEXT("FROM fixture_type WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":id"), Id);
	const int64 Rows = Statement.Execute([&OutType](const FSQLitePreparedStatement& InStatement)
	{
		OutType = ReadTypeRow(InStatement);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	return Rows == 1;
}

int32 FScenoFixtureRepo::ListTypes(TArray<FScenoFixtureTypeRow>& OutTypes)
{
	OutTypes.Reset();
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, name, manufacturer, category, gdtf_blob, footprint, modes_json, ")
		TEXT("width_cm, height_cm, depth_cm, weight_kg, power_watts, connectors FROM fixture_type ")
		TEXT("ORDER BY manufacturer COLLATE NOCASE, name COLLATE NOCASE;"));
	if (!Statement.IsValid())
	{
		return 0;
	}

	const int64 Rows = Statement.Execute([&OutTypes](const FSQLitePreparedStatement& InStatement)
	{
		OutTypes.Add(ReadTypeRow(InStatement));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	return static_cast<int32>(Rows);
}

bool FScenoFixtureRepo::FindTypeByManufacturerModel(const FString& Manufacturer, const FString& Model,
	FScenoFixtureTypeRow& OutType)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, name, manufacturer, category, gdtf_blob, footprint, modes_json, ")
		TEXT("width_cm, height_cm, depth_cm, weight_kg, power_watts, connectors FROM fixture_type ")
		TEXT("WHERE manufacturer = :manufacturer COLLATE NOCASE AND name = :name COLLATE NOCASE LIMIT 1;"));
	if (!Statement.IsValid())
	{
		return false;
	}

	Statement.SetBindingValueByName(TEXT(":manufacturer"), Manufacturer);
	Statement.SetBindingValueByName(TEXT(":name"), Model);
	const int64 Rows = Statement.Execute([&OutType](const FSQLitePreparedStatement& InStatement)
	{
		OutType = ReadTypeRow(InStatement);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});

	return Rows == 1;
}

bool FScenoFixtureRepo::DeleteType(const FString& Id)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM fixture_type WHERE id = :id;"));
	if (!Statement.IsValid() || Id.IsEmpty())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":id"), Id);
	return Statement.Execute();
}

int32 FScenoFixtureRepo::CountTypes()
{
	int32 Count = 0;
	Database.GetHandle().Execute(TEXT("SELECT COUNT(*) FROM fixture_type;"),
		[&Count](const FSQLitePreparedStatement& InStatement)
		{
			InStatement.GetColumnValueByIndex(0, Count);
			return ESQLitePreparedStatementExecuteRowResult::Continue;
		});
	return Count;
}
