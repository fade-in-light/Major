// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoPowerCommands.h"

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoPowerRepo.h"
#include "ScenoDataLog.h"

namespace
{
	FString AsCircuitNumber(double Value) { return FString::Printf(TEXT("%.3f"), Value); }

	TMap<FName, FString> RowValues(const FScenoCircuit& Circuit)
	{
		TMap<FName, FString> Values;
		Values.Add(TEXT("project_id"), Circuit.ProjectId);
		Values.Add(TEXT("name"), Circuit.Name);
		Values.Add(TEXT("phase"), Circuit.Phase);
		Values.Add(TEXT("voltage"), AsCircuitNumber(Circuit.Voltage));
		Values.Add(TEXT("breaker_amps"), AsCircuitNumber(Circuit.BreakerAmps));
		Values.Add(TEXT("cos_phi"), AsCircuitNumber(Circuit.CosPhi));
		return Values;
	}

	bool IsValidPhase(const FString& Phase)
	{
		return Phase == TEXT("L1") || Phase == TEXT("L2") || Phase == TEXT("L3")
			|| Phase == TEXT("mono");
	}
}

FScenoPowerCommands::FScenoPowerCommands(FScenoDatabase& InDatabase, FScenoChangeBus& InBus)
	: Database(InDatabase)
	, Bus(InBus)
{
}

bool FScenoPowerCommands::Validate(const FScenoCircuit& Circuit, FString& OutError)
{
	if (Circuit.ProjectId.IsEmpty())
	{
		OutError = TEXT("circuit sans projet");
		return false;
	}
	if (Circuit.Name.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("nom de circuit vide");
		return false;
	}
	if (!IsValidPhase(Circuit.Phase))
	{
		OutError = FString::Printf(TEXT("phase inconnue : %s (L1, L2, L3)"), *Circuit.Phase);
		return false;
	}
	if (!FMath::IsFinite(Circuit.Voltage) || Circuit.Voltage < 110.0 || Circuit.Voltage > 480.0)
	{
		OutError = FString::Printf(TEXT("tension hors 110..480 V : %.1f"), Circuit.Voltage);
		return false;
	}
	if (!FMath::IsFinite(Circuit.BreakerAmps) || Circuit.BreakerAmps <= 0.0
		|| Circuit.BreakerAmps > 400.0)
	{
		OutError = FString::Printf(TEXT("disjoncteur hors 0..400 A : %.1f"), Circuit.BreakerAmps);
		return false;
	}
	if (!FMath::IsFinite(Circuit.CosPhi) || Circuit.CosPhi <= 0.0 || Circuit.CosPhi > 1.0)
	{
		OutError = FString::Printf(TEXT("cos phi hors 0..1 : %.2f"), Circuit.CosPhi);
		return false;
	}
	return true;
}

void FScenoPowerCommands::Record(const FScenoChangeSet& ChangeSet, EScenoChangeOrigin Origin)
{
	FScenoChangeSet Published = ChangeSet;
	Published.Origin = Origin;

	if (UndoStack != nullptr)
	{
		UndoStack->Record(Published);
	}
	Bus.Publish(Published);
}

EScenoCommandStatus FScenoPowerCommands::CreateCircuit(FScenoCircuit& InOutCircuit,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (!Validate(InOutCircuit, OutError))
	{
		return EScenoCommandStatus::Rejected;
	}

	FScenoPowerRepo Repo(Database);
	FScenoCircuit Existing;
	if (!InOutCircuit.Id.IsEmpty() && Repo.GetById(InOutCircuit.Id, Existing))
	{
		OutError = FString::Printf(TEXT("circuit deja present : %s"), *InOutCircuit.Id);
		return EScenoCommandStatus::Conflict;
	}

	InOutCircuit.Name = InOutCircuit.Name.TrimStartAndEnd();
	if (!Repo.Create(InOutCircuit))
	{
		OutError = FString::Printf(TEXT("circuit non cree : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Circuit);
	TArray<FScenoFieldChange> NoChanges;
	ChangeSet.AddCreatedEntity(InOutCircuit.Id, MoveTemp(NoChanges), RowValues(InOutCircuit));
	Record(ChangeSet, Origin);

	UE_LOG(LogScenoData, Verbose, TEXT("[ScenoData] circuit %s (%s, %.0f A)"),
		*InOutCircuit.Name, *InOutCircuit.Phase, InOutCircuit.BreakerAmps);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoPowerCommands::RenameCircuit(const FString& CircuitId,
	const FString& Name, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (Name.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("nom de circuit vide");
		return EScenoCommandStatus::Rejected;
	}

	FScenoPowerRepo Repo(Database);
	FScenoCircuit Circuit;
	if (!Repo.GetById(CircuitId, Circuit))
	{
		OutError = FString::Printf(TEXT("circuit introuvable : %s"), *CircuitId);
		return EScenoCommandStatus::NotFound;
	}

	const FString CleanName = Name.TrimStartAndEnd();
	if (Circuit.Name == CleanName)
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("name"), Circuit.Name, CleanName));
	Circuit.Name = CleanName;
	if (!Repo.Update(Circuit))
	{
		OutError = FString::Printf(TEXT("circuit non ecrit : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Circuit);
	ChangeSet.AddEntity(CircuitId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoPowerCommands::SetBreaker(const FString& CircuitId, double BreakerAmps,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoPowerRepo Repo(Database);
	FScenoCircuit Circuit;
	if (!Repo.GetById(CircuitId, Circuit))
	{
		OutError = FString::Printf(TEXT("circuit introuvable : %s"), *CircuitId);
		return EScenoCommandStatus::NotFound;
	}
	if (!FMath::IsFinite(BreakerAmps) || BreakerAmps <= 0.0 || BreakerAmps > 400.0)
	{
		OutError = FString::Printf(TEXT("disjoncteur hors 0..400 A : %.1f"), BreakerAmps);
		return EScenoCommandStatus::Rejected;
	}
	if (FMath::IsNearlyEqual(Circuit.BreakerAmps, BreakerAmps, 1e-6))
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("breaker_amps"),
		AsCircuitNumber(Circuit.BreakerAmps), AsCircuitNumber(BreakerAmps)));
	Circuit.BreakerAmps = BreakerAmps;
	if (!Repo.Update(Circuit))
	{
		OutError = FString::Printf(TEXT("circuit non ecrit : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Circuit);
	ChangeSet.AddEntity(CircuitId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoPowerCommands::SetPhase(const FString& CircuitId, const FString& Phase,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (!IsValidPhase(Phase))
	{
		OutError = FString::Printf(TEXT("phase inconnue : %s (L1, L2, L3)"), *Phase);
		return EScenoCommandStatus::Rejected;
	}

	FScenoPowerRepo Repo(Database);
	FScenoCircuit Circuit;
	if (!Repo.GetById(CircuitId, Circuit))
	{
		OutError = FString::Printf(TEXT("circuit introuvable : %s"), *CircuitId);
		return EScenoCommandStatus::NotFound;
	}
	if (Circuit.Phase == Phase)
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("phase"), Circuit.Phase, Phase));
	Circuit.Phase = Phase;
	if (!Repo.Update(Circuit))
	{
		OutError = FString::Printf(TEXT("circuit non ecrit : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Circuit);
	ChangeSet.AddEntity(CircuitId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoPowerCommands::SetCosPhi(const FString& CircuitId, double CosPhi,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoPowerRepo Repo(Database);
	FScenoCircuit Circuit;
	if (!Repo.GetById(CircuitId, Circuit))
	{
		OutError = FString::Printf(TEXT("circuit introuvable : %s"), *CircuitId);
		return EScenoCommandStatus::NotFound;
	}
	if (!FMath::IsFinite(CosPhi) || CosPhi <= 0.0 || CosPhi > 1.0)
	{
		OutError = FString::Printf(TEXT("cos phi hors 0..1 : %.2f"), CosPhi);
		return EScenoCommandStatus::Rejected;
	}
	if (FMath::IsNearlyEqual(Circuit.CosPhi, CosPhi, 1e-6))
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("cos_phi"), AsCircuitNumber(Circuit.CosPhi), AsCircuitNumber(CosPhi)));
	Circuit.CosPhi = CosPhi;
	if (!Repo.Update(Circuit))
	{
		OutError = FString::Printf(TEXT("circuit non ecrit : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Circuit);
	ChangeSet.AddEntity(CircuitId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoPowerCommands::DeleteCircuit(const FString& CircuitId,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoPowerRepo Repo(Database);
	FScenoCircuit Circuit;
	if (!Repo.GetById(CircuitId, Circuit))
	{
		OutError = FString::Printf(TEXT("circuit introuvable : %s"), *CircuitId);
		return EScenoCommandStatus::NotFound;
	}

	const int32 Uses = Repo.CountFixtureUses(CircuitId);
	if (Uses > 0)
	{
		OutError = FString::Printf(
			TEXT("circuit encore charge par %d fixture(s) : les detacher avant de supprimer"), Uses);
		return EScenoCommandStatus::Rejected;
	}

	const TMap<FName, FString> Values = RowValues(Circuit);
	if (!Repo.Delete(CircuitId))
	{
		OutError = FString::Printf(TEXT("circuit non supprime : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Circuit);
	ChangeSet.AddRemovedEntity(CircuitId, Values);
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoPowerCommands::AssignFixture(const FString& FixtureId,
	const FString& CircuitId, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture Fixture;
	if (!Fixtures.GetById(FixtureId, Fixture))
	{
		OutError = FString::Printf(TEXT("fixture introuvable : %s"), *FixtureId);
		return EScenoCommandStatus::NotFound;
	}

	FScenoPowerRepo Repo(Database);
	FScenoCircuit Circuit;
	if (!Repo.GetById(CircuitId, Circuit))
	{
		OutError = FString::Printf(TEXT("circuit introuvable : %s"), *CircuitId);
		return EScenoCommandStatus::NotFound;
	}
	if (Fixture.CircuitId == CircuitId)
	{
		return EScenoCommandStatus::Applied;
	}

	const FString Previous = Fixture.CircuitId;
	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("circuit_id"), Previous, CircuitId));
	Fixture.CircuitId = CircuitId;
	if (!Fixtures.Update(Fixture))
	{
		OutError = FString::Printf(TEXT("fixture non ecrite : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Fixture);
	ChangeSet.AddEntity(FixtureId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoPowerCommands::ClearFixture(const FString& FixtureId,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture Fixture;
	if (!Fixtures.GetById(FixtureId, Fixture))
	{
		OutError = FString::Printf(TEXT("fixture introuvable : %s"), *FixtureId);
		return EScenoCommandStatus::NotFound;
	}
	if (Fixture.CircuitId.IsEmpty())
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("circuit_id"), Fixture.CircuitId, FString()));
	Fixture.CircuitId.Reset();
	if (!Fixtures.Update(Fixture))
	{
		OutError = FString::Printf(TEXT("fixture non ecrite : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Fixture);
	ChangeSet.AddEntity(FixtureId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}
