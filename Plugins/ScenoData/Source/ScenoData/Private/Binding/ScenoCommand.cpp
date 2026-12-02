// Copyright Epic Games, Inc. All Rights Reserved.

#include "Binding/ScenoCommand.h"

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "Patch/ScenoPatchAllocator.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoTypeModes.h"
#include "ScenoDataLog.h"

namespace
{
	// Un vrai rig depasse vite l'univers 32 : l'export grandMA3 du jeu de test va jusqu'a
	// l'univers 62. La limite est celle d'un show, pas celle d'un visualiseur.
	constexpr int32 MaxUniverse = 512;
	constexpr int32 MaxAddress = 512;
}

FScenoFixtureCommands::FScenoFixtureCommands(FScenoDatabase& InDatabase, FScenoChangeBus& InBus)
	: Database(InDatabase)
	, Bus(InBus)
	, Fixtures(InDatabase)
{
}

EScenoCommandStatus FScenoFixtureCommands::SetAddress(const FString& FixtureId, int32 Universe, int32 Address,
	EScenoChangeOrigin Origin, FString& OutError, int32 ExpectedRevision)
{
	FScenoFixture Fixture;
	if (!Fixtures.GetById(FixtureId, Fixture))
	{
		OutError = FString::Printf(TEXT("fixture introuvable : %s"), *FixtureId);
		return EScenoCommandStatus::NotFound;
	}

	if (Universe < 1 || Universe > MaxUniverse)
	{
		OutError = FString::Printf(TEXT("univers hors limites (1..%d) : %d"), MaxUniverse, Universe);
		return EScenoCommandStatus::Rejected;
	}

	if (Address < 1 || Address > MaxAddress)
	{
		OutError = FString::Printf(TEXT("adresse hors limites (1..%d) : %d"), MaxAddress, Address);
		return EScenoCommandStatus::Rejected;
	}

	if (ExpectedRevision >= 0 && ExpectedRevision != Fixture.Revision)
	{
		OutError = FString::Printf(TEXT("revision perimee : lue %d, en base %d"),
			ExpectedRevision, Fixture.Revision);
		return EScenoCommandStatus::Conflict;
	}

	if (Fixture.Universe == Universe && Fixture.Address == Address)
	{
		// Rien a changer : aucune ecriture, aucune publication.
		return EScenoCommandStatus::Applied;
	}

	if (Fixtures.CountAtAddressInProject(Fixture.ProjectId, Universe, Address, Fixture.Id) > 0)
	{
		OutError = FString::Printf(TEXT("adresse deja utilisee : univers %d adresse %d"), Universe, Address);
		return EScenoCommandStatus::Rejected;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("universe"), FString::FromInt(Fixture.Universe), FString::FromInt(Universe)));
	Changes.Add(FScenoFieldChange(TEXT("address"), FString::FromInt(Fixture.Address), FString::FromInt(Address)));

	Fixture.Universe = Universe;
	Fixture.Address = Address;
	return Write(Fixture, MoveTemp(Changes), Origin, OutError);
}

EScenoCommandStatus FScenoFixtureCommands::Move(const FString& FixtureId, const FVector& Location,
	EScenoChangeOrigin Origin, FString& OutError, int32 ExpectedRevision)
{
	FScenoFixture Fixture;
	if (!Fixtures.GetById(FixtureId, Fixture))
	{
		OutError = FString::Printf(TEXT("fixture introuvable : %s"), *FixtureId);
		return EScenoCommandStatus::NotFound;
	}

	if (ExpectedRevision >= 0 && ExpectedRevision != Fixture.Revision)
	{
		OutError = FString::Printf(TEXT("revision perimee : lue %d, en base %d"),
			ExpectedRevision, Fixture.Revision);
		return EScenoCommandStatus::Conflict;
	}

	if (Fixture.Location.Equals(Location, 0.001))
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("pos_x"),
		FString::SanitizeFloat(Fixture.Location.X), FString::SanitizeFloat(Location.X)));
	Changes.Add(FScenoFieldChange(TEXT("pos_y"),
		FString::SanitizeFloat(Fixture.Location.Y), FString::SanitizeFloat(Location.Y)));
	Changes.Add(FScenoFieldChange(TEXT("pos_z"),
		FString::SanitizeFloat(Fixture.Location.Z), FString::SanitizeFloat(Location.Z)));

	Fixture.Location = Location;
	return Write(Fixture, MoveTemp(Changes), Origin, OutError);
}

EScenoCommandStatus FScenoFixtureCommands::Write(FScenoFixture& Fixture, TArray<FScenoFieldChange>&& Changes,
	EScenoChangeOrigin Origin, FString& OutError)
{
	const int32 OldRevision = Fixture.Revision;
	int32 NewRevision = OldRevision;

	const EScenoWriteResult Result = Fixtures.UpdateOptimistic(Fixture, NewRevision);
	if (Result == EScenoWriteResult::Conflict)
	{
		OutError = FString::Printf(TEXT("conflit d'ecriture sur %s (revision %d)"), *Fixture.Id, OldRevision);
		return EScenoCommandStatus::Conflict;
	}
	if (Result == EScenoWriteResult::NotFound)
	{
		OutError = FString::Printf(TEXT("fixture introuvable : %s"), *Fixture.Id);
		return EScenoCommandStatus::NotFound;
	}
	if (Result != EScenoWriteResult::Ok)
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	Changes.Add(FScenoFieldChange(TEXT("revision"), FString::FromInt(OldRevision), FString::FromInt(NewRevision)));
	Fixture.Revision = NewRevision;

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Fixture, NewRevision);
	ChangeSet.AddEntity(Fixture.Id, MoveTemp(Changes));

	if (UndoStack != nullptr)
	{
		UndoStack->Record(ChangeSet);
	}
	Bus.Publish(ChangeSet);

	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoFixtureCommands::Import(TArray<FScenoFixture>& FixturesToImport,
	EScenoChangeOrigin Origin, FString& OutError)
{
	if (FixturesToImport.Num() == 0)
	{
		OutError = TEXT("liste vide");
		return EScenoCommandStatus::Rejected;
	}

	for (const FScenoFixture& Fixture : FixturesToImport)
	{
		if (Fixture.Universe < 1 || Fixture.Universe > MaxUniverse
			|| Fixture.Address < 1 || Fixture.Address > MaxAddress)
		{
			OutError = FString::Printf(TEXT("fixture %s hors limites : univers %d adresse %d"),
				*Fixture.Id, Fixture.Universe, Fixture.Address);
			return EScenoCommandStatus::Rejected;
		}
	}

	int32 Inserted = 0;
	if (!Fixtures.InsertBatch(FixturesToImport, Inserted))
	{
		OutError = FString::Printf(TEXT("import refuse : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	// Un import = un seul change set agrege. Chaque entite est marquee « creation » et porte la
	// ligne complete : l'undo la supprime, le redo la reinsere sans relire un fichier.
	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Fixture);
	for (const FScenoFixture& Fixture : FixturesToImport)
	{
		TArray<FScenoFieldChange> Changes;
		Changes.Add(FScenoFieldChange(TEXT("universe"), FString(), FString::FromInt(Fixture.Universe)));
		Changes.Add(FScenoFieldChange(TEXT("address"), FString(), FString::FromInt(Fixture.Address)));
		Changes.Add(FScenoFieldChange(TEXT("pos_x"), FString(), FString::SanitizeFloat(Fixture.Location.X)));
		Changes.Add(FScenoFieldChange(TEXT("pos_y"), FString(), FString::SanitizeFloat(Fixture.Location.Y)));
		Changes.Add(FScenoFieldChange(TEXT("pos_z"), FString(), FString::SanitizeFloat(Fixture.Location.Z)));
		Changes.Add(FScenoFieldChange(TEXT("rot_pitch"), FString(), FString::SanitizeFloat(Fixture.Rotation.Pitch)));
		Changes.Add(FScenoFieldChange(TEXT("rot_yaw"), FString(), FString::SanitizeFloat(Fixture.Rotation.Yaw)));
		Changes.Add(FScenoFieldChange(TEXT("rot_roll"), FString(), FString::SanitizeFloat(Fixture.Rotation.Roll)));
		Changes.Add(FScenoFieldChange(TEXT("revision"), FString(), TEXT("0")));

		TMap<FName, FString> CreatedValues;
		CreatedValues.Add(TEXT("project_id"), Fixture.ProjectId);
		CreatedValues.Add(TEXT("layer_id"), Fixture.LayerId);
		CreatedValues.Add(TEXT("type_id"), Fixture.TypeId);
		CreatedValues.Add(TEXT("dmx_mode"), Fixture.DmxMode);
		CreatedValues.Add(TEXT("universe"), FString::FromInt(Fixture.Universe));
		CreatedValues.Add(TEXT("address"), FString::FromInt(Fixture.Address));
		CreatedValues.Add(TEXT("pos_x"), FString::SanitizeFloat(Fixture.Location.X));
		CreatedValues.Add(TEXT("pos_y"), FString::SanitizeFloat(Fixture.Location.Y));
		CreatedValues.Add(TEXT("pos_z"), FString::SanitizeFloat(Fixture.Location.Z));
		CreatedValues.Add(TEXT("rot_pitch"), FString::SanitizeFloat(Fixture.Rotation.Pitch));
		CreatedValues.Add(TEXT("rot_yaw"), FString::SanitizeFloat(Fixture.Rotation.Yaw));
		CreatedValues.Add(TEXT("rot_roll"), FString::SanitizeFloat(Fixture.Rotation.Roll));
		CreatedValues.Add(TEXT("meta_json"), Fixture.MetaJson);
		ChangeSet.AddCreatedEntity(Fixture.Id, MoveTemp(Changes), MoveTemp(CreatedValues));
	}

	if (UndoStack != nullptr)
	{
		UndoStack->Record(ChangeSet);
	}
	Bus.Publish(ChangeSet);
	UE_LOG(LogScenoData, Verbose, TEXT("[ScenoData] Import de %d fixtures : 1 change set."), Inserted);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoFixtureCommands::AutoPatch(const FString& ProjectId, int32 FirstUniverse,
	int32 LastUniverse, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (FirstUniverse < 1 || LastUniverse > MaxUniverse || FirstUniverse > LastUniverse)
	{
		OutError = FString::Printf(TEXT("etendue d'univers invalide (%d..%d)"), FirstUniverse, LastUniverse);
		return EScenoCommandStatus::Rejected;
	}

	TArray<FScenoFixture> All;
	if (Fixtures.ListByProject(ProjectId, All) <= 0)
	{
		OutError = TEXT("aucune fixture dans ce projet");
		return EScenoCommandStatus::Rejected;
	}

	// Ordre deterministe : adresse actuelle puis identifiant. Sans ce tri, l'ordre rendu par la
	// base deciderait des adresses attribuees et deux executions donneraient des resultats
	// differents.
	All.Sort([](const FScenoFixture& Left, const FScenoFixture& Right)
	{
		if (Left.Universe != Right.Universe)
		{
			return Left.Universe < Right.Universe;
		}
		if (Left.Address != Right.Address)
		{
			return Left.Address < Right.Address;
		}
		return Left.Id < Right.Id;
	});

	TArray<FScenoPatchSlot> Slots;
	Slots.Reserve(All.Num());
	for (const FScenoFixture& Fixture : All)
	{
		// Footprint du mode que la fixture porte reellement (`ModesJson`), avec repli sur le
		// footprint du type quand le mode est inconnu ; un type inconnu occupe une place.
		FScenoFixtureTypeRow Type;
		int32 Footprint = 0;
		FString ModesJson;
		int32 TypeFootprint = 0;
		if (Fixtures.GetType(Fixture.TypeId, Type))
		{
			ModesJson = Type.ModesJson;
			TypeFootprint = Type.Footprint;
		}
		Footprint = ScenoTypeModes::ResolveFootprint(ModesJson, Fixture.DmxMode, TypeFootprint);

		FScenoPatchSlot Slot;
		Slot.FixtureId = Fixture.Id;
		Slot.Universe = Fixture.Universe;
		Slot.Address = Fixture.Address;
		Slot.Footprint = Footprint;
		Slots.Add(Slot);
	}

	// Un patch deja en chevauchement est refuse : renumeroter masquerait le probleme au lieu
	// de le montrer, et l'utilisateur ne saurait plus quelle fixture etait en double.
	const TArray<FString> Existing = FScenoPatchAllocator::Conflicts(Slots);
	if (Existing.Num() > 0)
	{
		OutError = FString::Printf(TEXT("patch existant en conflit (%d fixture(s)) : %s"),
			Existing.Num(), *FString::Join(Existing, TEXT(", ")));
		return EScenoCommandStatus::Rejected;
	}

	FScenoPatchAllocator Allocator(FirstUniverse, LastUniverse);
	const TArray<FScenoPatchAssignment> Assignments = Allocator.AutoPatch(Slots);

	// Une seule transaction pour tout le projet : un Ctrl+Z rend toutes les adresses d'avant.
	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Fixture);
	int32 Changed = 0;
	for (int32 Index = 0; Index < All.Num(); ++Index)
	{
		const FScenoPatchAssignment& Assignment = Assignments[Index];
		if (!Assignment.bAssigned)
		{
			continue;
		}

		FScenoFixture& Fixture = All[Index];
		if (Fixture.Universe == Assignment.Universe && Fixture.Address == Assignment.Address)
		{
			continue;
		}

		TArray<FScenoFieldChange> Changes;
		Changes.Add(FScenoFieldChange(TEXT("universe"),
			FString::FromInt(Fixture.Universe), FString::FromInt(Assignment.Universe)));
		Changes.Add(FScenoFieldChange(TEXT("address"),
			FString::FromInt(Fixture.Address), FString::FromInt(Assignment.Address)));

		const int32 OldRevision = Fixture.Revision;
		int32 NewRevision = OldRevision;
		Fixture.Universe = Assignment.Universe;
		Fixture.Address = Assignment.Address;

		// Ecriture ligne par ligne : si une seule echoue, les precedentes sont deja ecrites.
		// Le cas est signale, jamais silencieux ; une transaction SQL englobante viendra avec
		// les operations de masse (E11 n'en a pas besoin pour un patch de quelques centaines).
		const EScenoWriteResult Result = Fixtures.UpdateOptimistic(Fixture, NewRevision);
		if (Result != EScenoWriteResult::Ok)
		{
			OutError = FString::Printf(TEXT("ecriture impossible sur %s : %s"),
				*Fixture.Id, *Database.GetLastError());
			return EScenoCommandStatus::Error;
		}

		Changes.Add(FScenoFieldChange(TEXT("revision"),
			FString::FromInt(OldRevision), FString::FromInt(NewRevision)));
		Fixture.Revision = NewRevision;
		ChangeSet.AddEntity(Fixture.Id, MoveTemp(Changes));
		++Changed;
	}

	if (Changed == 0)
	{
		OutError = TEXT("patch deja coherent : aucun deplacement");
		return EScenoCommandStatus::Applied;
	}

	if (UndoStack != nullptr)
	{
		UndoStack->Record(ChangeSet);
	}
	Bus.Publish(ChangeSet);

	UE_LOG(LogScenoData, Display,
		TEXT("[ScenoData] patch auto : %d fixture(s) renumerotee(s) sur les univers %d..%d, 1 transaction."),
		Changed, FirstUniverse, LastUniverse);
	return EScenoCommandStatus::Applied;
}
