// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoCableCommands.h"

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Scene/ScenoCableLabels.h"
#include "ScenoDataLog.h"
#include "Scene/ScenoCabling.h"

namespace
{
	FString AsCableNumber(double Value) { return FString::Printf(TEXT("%.3f"), Value); }

	TMap<FName, FString> RowValues(const FScenoCable& Cable)
	{
		TMap<FName, FString> Values;
		Values.Add(TEXT("project_id"), Cable.ProjectId);
		Values.Add(TEXT("from_fixture"), Cable.FromFixture);
		Values.Add(TEXT("to_fixture"), Cable.ToFixture);
		Values.Add(TEXT("connector"), Cable.Connector);
		Values.Add(TEXT("length_m"), AsCableNumber(Cable.LengthM));
		Values.Add(TEXT("notes"), Cable.Notes);
		Values.Add(TEXT("label"), Cable.Label);
		return Values;
	}
}

FScenoCableCommands::FScenoCableCommands(FScenoDatabase& InDatabase, FScenoChangeBus& InBus)
	: Database(InDatabase)
	, Bus(InBus)
{
}

void FScenoCableCommands::Record(const FScenoChangeSet& ChangeSet, EScenoChangeOrigin Origin)
{
	FScenoChangeSet Published = ChangeSet;
	Published.Origin = Origin;

	if (UndoStack != nullptr)
	{
		UndoStack->Record(Published);
	}
	Bus.Publish(Published);
}

EScenoCommandStatus FScenoCableCommands::CreateCable(FScenoCable& InOutCable,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (InOutCable.ProjectId.IsEmpty())
	{
		OutError = TEXT("cable sans projet");
		return EScenoCommandStatus::Rejected;
	}
	if (InOutCable.FromFixture.IsEmpty() || InOutCable.ToFixture.IsEmpty())
	{
		OutError = TEXT("cable sans extremite");
		return EScenoCommandStatus::Rejected;
	}
	if (InOutCable.FromFixture == InOutCable.ToFixture)
	{
		OutError = TEXT("un cable ne relie pas une fixture a elle-meme");
		return EScenoCommandStatus::Rejected;
	}
	if (InOutCable.Connector.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("connecteur vide");
		return EScenoCommandStatus::Rejected;
	}

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture From;
	FScenoFixture To;
	if (!Fixtures.GetById(InOutCable.FromFixture, From)
		|| !Fixtures.GetById(InOutCable.ToFixture, To))
	{
		OutError = TEXT("fixture d'extremite introuvable");
		return EScenoCommandStatus::NotFound;
	}
	if (From.ProjectId != InOutCable.ProjectId || To.ProjectId != InOutCable.ProjectId)
	{
		OutError = TEXT("les deux fixtures doivent appartenir au projet du cable");
		return EScenoCommandStatus::Rejected;
	}

	FScenoCableRepo Cables(Database);
	TArray<FScenoCable> Existing;
	Cables.ListByProject(InOutCable.ProjectId, Existing);
	for (const FScenoCable& Other : Existing)
	{
		const bool bSame = Other.FromFixture == InOutCable.FromFixture
			&& Other.ToFixture == InOutCable.ToFixture
			&& Other.Connector == InOutCable.Connector;
		if (bSame)
		{
			OutError = FString::Printf(TEXT("cable deja trace : %s -> %s (%s)"),
				*InOutCable.FromFixture, *InOutCable.ToFixture, *InOutCable.Connector);
			return EScenoCommandStatus::Conflict;
		}
	}

	if (InOutCable.LengthM <= 0.0)
	{
		InOutCable.LengthM = ScenoCabling::LengthBetween(From.Location, To.Location);
	}
	if (!FMath::IsFinite(InOutCable.LengthM) || InOutCable.LengthM < 0.0)
	{
		OutError = FString::Printf(TEXT("longueur invalide : %.3f"), InOutCable.LengthM);
		return EScenoCommandStatus::Rejected;
	}

	InOutCable.Connector = InOutCable.Connector.TrimStartAndEnd();

	// P1 : etiquette terrain, attribuee a la creation seulement. Le prefixe vient du calque de
	// la fixture de depart ; un cable qui arrive avec un libelle le garde tel quel (import).
	if (InOutCable.Label.IsEmpty())
	{
		FString LayerName;
		FScenoLayerRepo Layers(Database);
		FScenoLayer Layer;
		if (!From.LayerId.IsEmpty() && Layers.GetById(From.LayerId, Layer))
		{
			LayerName = Layer.Name;
		}
		ScenoCableLabels::AssignLabel(InOutCable, Existing, LayerName);
	}

	if (!Cables.Create(InOutCable))
	{
		OutError = FString::Printf(TEXT("cable non enregistre : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Cable);
	TArray<FScenoFieldChange> NoChanges;
	ChangeSet.AddCreatedEntity(InOutCable.Id, MoveTemp(NoChanges), RowValues(InOutCable));
	Record(ChangeSet, Origin);

	UE_LOG(LogScenoData, Verbose, TEXT("[ScenoData] cable %s -> %s (%.1f m, %s)"),
		*InOutCable.FromFixture, *InOutCable.ToFixture, InOutCable.LengthM, *InOutCable.Connector);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoCableCommands::SetLength(const FString& CableId, double LengthM,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoCableRepo Cables(Database);
	FScenoCable Cable;
	if (!Cables.GetById(CableId, Cable))
	{
		OutError = FString::Printf(TEXT("cable introuvable : %s"), *CableId);
		return EScenoCommandStatus::NotFound;
	}
	if (!FMath::IsFinite(LengthM) || LengthM <= 0.0)
	{
		OutError = FString::Printf(TEXT("longueur invalide : %.3f (metres, > 0)"), LengthM);
		return EScenoCommandStatus::Rejected;
	}
	if (FMath::IsNearlyEqual(Cable.LengthM, LengthM, 1e-4))
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("length_m"), AsCableNumber(Cable.LengthM), AsCableNumber(LengthM)));
	Cable.LengthM = LengthM;
	if (!Cables.Update(Cable))
	{
		OutError = FString::Printf(TEXT("cable non ecrit : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Cable);
	ChangeSet.AddEntity(CableId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoCableCommands::SetConnector(const FString& CableId,
	const FString& Connector, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (Connector.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("connecteur vide");
		return EScenoCommandStatus::Rejected;
	}

	FScenoCableRepo Cables(Database);
	FScenoCable Cable;
	if (!Cables.GetById(CableId, Cable))
	{
		OutError = FString::Printf(TEXT("cable introuvable : %s"), *CableId);
		return EScenoCommandStatus::NotFound;
	}

	const FString CleanConnector = Connector.TrimStartAndEnd();
	if (Cable.Connector == CleanConnector)
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("connector"), Cable.Connector, CleanConnector));
	Cable.Connector = CleanConnector;
	if (!Cables.Update(Cable))
	{
		OutError = FString::Printf(TEXT("cable non ecrit : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Cable);
	ChangeSet.AddEntity(CableId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoCableCommands::SetNotes(const FString& CableId, const FString& Notes,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoCableRepo Cables(Database);
	FScenoCable Cable;
	if (!Cables.GetById(CableId, Cable))
	{
		OutError = FString::Printf(TEXT("cable introuvable : %s"), *CableId);
		return EScenoCommandStatus::NotFound;
	}
	if (Cable.Notes == Notes)
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("notes"), Cable.Notes, Notes));
	Cable.Notes = Notes;
	if (!Cables.Update(Cable))
	{
		OutError = FString::Printf(TEXT("cable non ecrit : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Cable);
	ChangeSet.AddEntity(CableId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoCableCommands::DeleteCable(const FString& CableId,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoCableRepo Cables(Database);
	FScenoCable Cable;
	if (!Cables.GetById(CableId, Cable))
	{
		OutError = FString::Printf(TEXT("cable introuvable : %s"), *CableId);
		return EScenoCommandStatus::NotFound;
	}

	const TMap<FName, FString> Values = RowValues(Cable);
	if (!Cables.Delete(CableId))
	{
		OutError = FString::Printf(TEXT("cable non supprime : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Cable);
	ChangeSet.AddRemovedEntity(CableId, Values);
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}
