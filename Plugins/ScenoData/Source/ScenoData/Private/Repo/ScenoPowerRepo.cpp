// Copyright Epic Games, Inc. All Rights Reserved.

#include "Repo/ScenoPowerRepo.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoRepoInternal.h"

namespace
{
	const TCHAR* InsertCircuitSql =
		TEXT("INSERT INTO circuit (id, project_id, name, phase, voltage, breaker_amps, cos_phi) ")
		TEXT("VALUES (:id, :project, :name, :phase, :voltage, :breaker, :cos);");

	const TCHAR* UpdateCircuitSql =
		TEXT("UPDATE circuit SET name = :name, phase = :phase, voltage = :voltage, ")
		TEXT("breaker_amps = :breaker, cos_phi = :cos, revision = revision + 1 WHERE id = :id;");

	const TCHAR* SelectCircuitColumns =
		TEXT("SELECT id, project_id, name, phase, voltage, breaker_amps, cos_phi, revision FROM circuit");

	FScenoCircuit ReadCircuit(const FSQLitePreparedStatement& Statement)
	{
		FScenoCircuit Circuit;
		Circuit.Id = ScenoRepo::ReadString(Statement, TEXT("id"));
		Circuit.ProjectId = ScenoRepo::ReadString(Statement, TEXT("project_id"));
		Circuit.Name = ScenoRepo::ReadString(Statement, TEXT("name"));
		Circuit.Phase = ScenoRepo::ReadString(Statement, TEXT("phase"));
		Circuit.Voltage = ScenoRepo::ReadFloat(Statement, TEXT("voltage"));
		Circuit.BreakerAmps = ScenoRepo::ReadFloat(Statement, TEXT("breaker_amps"));
		Circuit.CosPhi = ScenoRepo::ReadFloat(Statement, TEXT("cos_phi"));
		Circuit.Revision = ScenoRepo::ReadInt(Statement, TEXT("revision"));
		return Circuit;
	}

	void BindCircuit(FSQLitePreparedStatement& Statement, const FScenoCircuit& Circuit)
	{
		Statement.SetBindingValueByName(TEXT(":project"), Circuit.ProjectId);
		Statement.SetBindingValueByName(TEXT(":name"), Circuit.Name);
		Statement.SetBindingValueByName(TEXT(":phase"), Circuit.Phase);
		Statement.SetBindingValueByName(TEXT(":voltage"), Circuit.Voltage);
		Statement.SetBindingValueByName(TEXT(":breaker"), Circuit.BreakerAmps);
		Statement.SetBindingValueByName(TEXT(":cos"), Circuit.CosPhi);
	}
}

bool FScenoPowerRepo::Create(FScenoCircuit& InOutCircuit)
{
	if (InOutCircuit.ProjectId.IsEmpty() || InOutCircuit.Name.TrimStartAndEnd().IsEmpty())
	{
		return false;
	}
	if (InOutCircuit.Id.IsEmpty())
	{
		InOutCircuit.Id = ScenoRepo::NewId();
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(InsertCircuitSql);
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":id"), InOutCircuit.Id);
	BindCircuit(Statement, InOutCircuit);
	return Statement.Execute();
}

bool FScenoPowerRepo::Update(const FScenoCircuit& Circuit)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(UpdateCircuitSql);
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":id"), Circuit.Id);
	BindCircuit(Statement, Circuit);
	return Statement.Execute();
}

bool FScenoPowerRepo::GetById(const FString& Id, FScenoCircuit& OutCircuit)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, name, phase, voltage, breaker_amps, cos_phi, revision ")
		TEXT("FROM circuit WHERE id = :id LIMIT 1;"));
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":id"), Id);

	const int64 Rows = Statement.Execute([&OutCircuit](const FSQLitePreparedStatement& InStatement)
	{
		OutCircuit = ReadCircuit(InStatement);
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Rows == 1;
}

bool FScenoPowerRepo::Delete(const FString& Id)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("DELETE FROM circuit WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":id"), Id);
	return Statement.Execute();
}

int32 FScenoPowerRepo::ListByProject(const FString& ProjectId, TArray<FScenoCircuit>& OutCircuits)
{
	OutCircuits.Reset();

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT id, project_id, name, phase, voltage, breaker_amps, cos_phi, revision ")
		TEXT("FROM circuit WHERE project_id = :project ORDER BY name;"));
	if (!Statement.IsValid())
	{
		return 0;
	}
	Statement.SetBindingValueByName(TEXT(":project"), ProjectId);
	Statement.Execute([&OutCircuits](const FSQLitePreparedStatement& InStatement)
	{
		OutCircuits.Add(ReadCircuit(InStatement));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return OutCircuits.Num();
}

int32 FScenoPowerRepo::CountFixtureUses(const FString& CircuitId)
{
	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT COUNT(*) AS uses FROM fixture WHERE circuit_id = :circuit;"));
	if (!Statement.IsValid())
	{
		return 0;
	}
	Statement.SetBindingValueByName(TEXT(":circuit"), CircuitId);

	int32 Uses = 0;
	Statement.Execute([&Uses](const FSQLitePreparedStatement& InStatement)
	{
		Uses = ScenoRepo::ReadInt(InStatement, TEXT("uses"));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Uses;
}

bool FScenoPowerRepo::SetTypePower(const FString& TypeId, double Watts)
{
	if (TypeId.IsEmpty() || Watts < 0.0)
	{
		return false;
	}

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("UPDATE fixture_type SET power_watts = :watts WHERE id = :id;"));
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":watts"), Watts);
	Statement.SetBindingValueByName(TEXT(":id"), TypeId);
	return Statement.Execute();
}

bool FScenoPowerRepo::GetTypePower(const FString& TypeId, double& OutWatts)
{
	OutWatts = 0.0;

	FSQLitePreparedStatement Statement = Database.GetHandle().PrepareStatement(
		TEXT("SELECT power_watts FROM fixture_type WHERE id = :id LIMIT 1;"));
	if (!Statement.IsValid())
	{
		return false;
	}
	Statement.SetBindingValueByName(TEXT(":id"), TypeId);

	const int64 Rows = Statement.Execute([&OutWatts](const FSQLitePreparedStatement& InStatement)
	{
		OutWatts = ScenoRepo::ReadFloat(InStatement, TEXT("power_watts"));
		return ESQLitePreparedStatementExecuteRowResult::Continue;
	});
	return Rows == 1;
}
