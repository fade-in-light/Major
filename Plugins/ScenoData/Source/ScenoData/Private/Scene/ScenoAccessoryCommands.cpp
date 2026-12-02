// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoAccessoryCommands.h"

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "Repo/ScenoAccessoryRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "ScenoDataLog.h"

namespace
{
	FString AsNumber(double Value) { return FString::Printf(TEXT("%.6f"), Value); }

	TMap<FName, FString> RowValues(const FScenoAccessory& Accessory)
	{
		TMap<FName, FString> Values;
		Values.Add(TEXT("project_id"), Accessory.ProjectId);
		Values.Add(TEXT("kind"), FString(ScenoAccessoryKinds::ToString(Accessory.Kind)));
		Values.Add(TEXT("name"), Accessory.Name);
		Values.Add(TEXT("reference"), Accessory.Reference);
		Values.Add(TEXT("transmission"), AsNumber(Accessory.Transmission));
		Values.Add(TEXT("mired_shift"), AsNumber(Accessory.MiredShift));
		Values.Add(TEXT("angle_degrees"), AsNumber(Accessory.AngleDegrees));
		Values.Add(TEXT("image"), Accessory.Image);
		return Values;
	}

	FString SlotEntityId(const FString& FixtureId, int32 Slot)
	{
		return FString::Printf(TEXT("%s|%d"), *FixtureId, Slot);
	}
}

FScenoAccessoryCommands::FScenoAccessoryCommands(FScenoDatabase& InDatabase, FScenoChangeBus& InBus)
	: Database(InDatabase)
	, Bus(InBus)
{
}

bool FScenoAccessoryCommands::Validate(const FScenoAccessory& Accessory, FString& OutError)
{
	if (Accessory.ProjectId.IsEmpty())
	{
		OutError = TEXT("accessoire sans projet");
		return false;
	}
	if (Accessory.Name.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("nom d'accessoire vide");
		return false;
	}
	if (!FMath::IsFinite(Accessory.Transmission)
		|| Accessory.Transmission < 0.0 || Accessory.Transmission > 1.0)
	{
		OutError = FString::Printf(
			TEXT("transmission hors 0..1 : %.3f (facteur de flux, pas un pourcentage)"),
			Accessory.Transmission);
		return false;
	}
	if (!FMath::IsFinite(Accessory.AngleDegrees) || Accessory.AngleDegrees < 0.0
		|| Accessory.AngleDegrees > 180.0)
	{
		OutError = FString::Printf(TEXT("angle hors 0..180 : %.1f"), Accessory.AngleDegrees);
		return false;
	}
	if (!FMath::IsFinite(Accessory.MiredShift))
	{
		OutError = TEXT("virage de couleur invalide");
		return false;
	}
	return true;
}

void FScenoAccessoryCommands::Record(const FScenoChangeSet& ChangeSet, EScenoChangeOrigin Origin)
{
	FScenoChangeSet Published = ChangeSet;
	Published.Origin = Origin;

	if (UndoStack != nullptr)
	{
		UndoStack->Record(Published);
	}
	Bus.Publish(Published);
}

EScenoCommandStatus FScenoAccessoryCommands::CreateAccessory(FScenoAccessory& InOutAccessory,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (!Validate(InOutAccessory, OutError))
	{
		return EScenoCommandStatus::Rejected;
	}

	FScenoAccessoryRepo Repo(Database);
	FScenoAccessory Existing;
	if (!InOutAccessory.Id.IsEmpty() && Repo.GetById(InOutAccessory.Id, Existing))
	{
		OutError = FString::Printf(TEXT("accessoire deja present : %s"), *InOutAccessory.Id);
		return EScenoCommandStatus::Conflict;
	}

	InOutAccessory.Name = InOutAccessory.Name.TrimStartAndEnd();
	if (!Repo.Create(InOutAccessory))
	{
		OutError = FString::Printf(TEXT("creation impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Accessory);
	TArray<FScenoFieldChange> NoChanges;
	ChangeSet.AddCreatedEntity(InOutAccessory.Id, MoveTemp(NoChanges), RowValues(InOutAccessory));
	Record(ChangeSet, Origin);

	UE_LOG(LogScenoData, Verbose, TEXT("[ScenoData] accessoire cree : %s (%s)"),
		*InOutAccessory.Name, ScenoAccessoryKinds::ToString(InOutAccessory.Kind));
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoAccessoryCommands::RenameAccessory(const FString& AccessoryId,
	const FString& Name, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (Name.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("nom d'accessoire vide");
		return EScenoCommandStatus::Rejected;
	}

	FScenoAccessoryRepo Repo(Database);
	FScenoAccessory Accessory;
	if (!Repo.GetById(AccessoryId, Accessory))
	{
		OutError = FString::Printf(TEXT("accessoire introuvable : %s"), *AccessoryId);
		return EScenoCommandStatus::NotFound;
	}

	const FString CleanName = Name.TrimStartAndEnd();
	if (Accessory.Name == CleanName)
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("name"), Accessory.Name, CleanName));
	Accessory.Name = CleanName;
	if (!Repo.Update(Accessory))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Accessory);
	ChangeSet.AddEntity(AccessoryId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoAccessoryCommands::SetTransmission(const FString& AccessoryId,
	double Transmission, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoAccessoryRepo Repo(Database);
	FScenoAccessory Accessory;
	if (!Repo.GetById(AccessoryId, Accessory))
	{
		OutError = FString::Printf(TEXT("accessoire introuvable : %s"), *AccessoryId);
		return EScenoCommandStatus::NotFound;
	}

	if (!FMath::IsFinite(Transmission) || Transmission < 0.0 || Transmission > 1.0)
	{
		OutError = FString::Printf(
			TEXT("transmission hors 0..1 : %.3f (facteur de flux, pas un pourcentage)"), Transmission);
		return EScenoCommandStatus::Rejected;
	}
	if (FMath::IsNearlyEqual(Accessory.Transmission, Transmission, 1e-6))
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("transmission"),
		AsNumber(Accessory.Transmission), AsNumber(Transmission)));
	Accessory.Transmission = Transmission;
	if (!Repo.Update(Accessory))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Accessory);
	ChangeSet.AddEntity(AccessoryId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoAccessoryCommands::SetMiredShift(const FString& AccessoryId,
	double MiredShift, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoAccessoryRepo Repo(Database);
	FScenoAccessory Accessory;
	if (!Repo.GetById(AccessoryId, Accessory))
	{
		OutError = FString::Printf(TEXT("accessoire introuvable : %s"), *AccessoryId);
		return EScenoCommandStatus::NotFound;
	}

	if (!FMath::IsFinite(MiredShift))
	{
		OutError = TEXT("virage de couleur invalide");
		return EScenoCommandStatus::Rejected;
	}
	if (FMath::IsNearlyEqual(Accessory.MiredShift, MiredShift, 1e-6))
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("mired_shift"),
		AsNumber(Accessory.MiredShift), AsNumber(MiredShift)));
	Accessory.MiredShift = MiredShift;
	if (!Repo.Update(Accessory))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Accessory);
	ChangeSet.AddEntity(AccessoryId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoAccessoryCommands::SetAngle(const FString& AccessoryId,
	double AngleDegrees, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoAccessoryRepo Repo(Database);
	FScenoAccessory Accessory;
	if (!Repo.GetById(AccessoryId, Accessory))
	{
		OutError = FString::Printf(TEXT("accessoire introuvable : %s"), *AccessoryId);
		return EScenoCommandStatus::NotFound;
	}

	if (!FMath::IsFinite(AngleDegrees) || AngleDegrees < 0.0 || AngleDegrees > 180.0)
	{
		OutError = FString::Printf(TEXT("angle hors 0..180 : %.1f"), AngleDegrees);
		return EScenoCommandStatus::Rejected;
	}
	if (FMath::IsNearlyEqual(Accessory.AngleDegrees, AngleDegrees, 1e-6))
	{
		return EScenoCommandStatus::Applied;
	}

	TArray<FScenoFieldChange> Changes;
	Changes.Add(FScenoFieldChange(TEXT("angle_degrees"),
		AsNumber(Accessory.AngleDegrees), AsNumber(AngleDegrees)));
	Accessory.AngleDegrees = AngleDegrees;
	if (!Repo.Update(Accessory))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Accessory);
	ChangeSet.AddEntity(AccessoryId, MoveTemp(Changes));
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoAccessoryCommands::DeleteAccessory(const FString& AccessoryId,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	FScenoAccessoryRepo Repo(Database);
	FScenoAccessory Accessory;
	if (!Repo.GetById(AccessoryId, Accessory))
	{
		OutError = FString::Printf(TEXT("accessoire introuvable : %s"), *AccessoryId);
		return EScenoCommandStatus::NotFound;
	}

	const int32 Uses = Repo.CountFixtureUses(AccessoryId);
	if (Uses > 0)
	{
		OutError = FString::Printf(
			TEXT("accessoire encore porte par %d fixture(s) : le retirer avant de supprimer"), Uses);
		return EScenoCommandStatus::Rejected;
	}

	const TMap<FName, FString> Values = RowValues(Accessory);
	if (!Repo.Delete(AccessoryId))
	{
		OutError = FString::Printf(TEXT("suppression impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::Accessory);
	ChangeSet.AddRemovedEntity(AccessoryId, Values);
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoAccessoryCommands::AssignToFixture(const FString& FixtureId, int32 Slot,
	const FString& AccessoryId, EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (Slot < 1 || Slot > FScenoAccessoryRepo::NumSlots)
	{
		OutError = FString::Printf(TEXT("emplacement hors 1..%d : %d"),
			FScenoAccessoryRepo::NumSlots, Slot);
		return EScenoCommandStatus::Rejected;
	}

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture Fixture;
	if (!Fixtures.GetById(FixtureId, Fixture))
	{
		OutError = FString::Printf(TEXT("fixture introuvable : %s"), *FixtureId);
		return EScenoCommandStatus::NotFound;
	}

	FScenoAccessoryRepo Repo(Database);
	FScenoAccessory Accessory;
	if (!Repo.GetById(AccessoryId, Accessory))
	{
		OutError = FString::Printf(TEXT("accessoire introuvable : %s"), *AccessoryId);
		return EScenoCommandStatus::NotFound;
	}

	FString Occupant;
	if (Repo.GetFixtureSlot(FixtureId, Slot, Occupant))
	{
		if (Occupant == AccessoryId)
		{
			return EScenoCommandStatus::Applied;
		}
		OutError = FString::Printf(
			TEXT("emplacement %d deja occupe (%s) : le vider avant d'en poser un autre"),
			Slot, *Occupant);
		return EScenoCommandStatus::Rejected;
	}

	if (!Repo.SetFixtureSlot(FixtureId, Slot, AccessoryId))
	{
		OutError = FString::Printf(TEXT("pose impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	TMap<FName, FString> Values;
	Values.Add(TEXT("accessory_id"), AccessoryId);

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::FixtureAccessory);
	TArray<FScenoFieldChange> NoChanges;
	ChangeSet.AddCreatedEntity(SlotEntityId(FixtureId, Slot), MoveTemp(NoChanges), MoveTemp(Values));
	Record(ChangeSet, Origin);

	UE_LOG(LogScenoData, Verbose, TEXT("[ScenoData] accessoire %s pose sur %s emplacement %d"),
		*Accessory.Name, *FixtureId, Slot);
	return EScenoCommandStatus::Applied;
}

EScenoCommandStatus FScenoAccessoryCommands::ClearFixtureSlot(const FString& FixtureId, int32 Slot,
	EScenoChangeOrigin Origin, FString& OutError)
{
	OutError.Reset();
	if (Slot < 1 || Slot > FScenoAccessoryRepo::NumSlots)
	{
		OutError = FString::Printf(TEXT("emplacement hors 1..%d : %d"),
			FScenoAccessoryRepo::NumSlots, Slot);
		return EScenoCommandStatus::Rejected;
	}

	FScenoAccessoryRepo Repo(Database);
	FString Occupant;
	if (!Repo.GetFixtureSlot(FixtureId, Slot, Occupant))
	{
		return EScenoCommandStatus::Applied;
	}

	if (!Repo.ClearFixtureSlot(FixtureId, Slot))
	{
		OutError = FString::Printf(TEXT("retrait impossible : %s"), *Database.GetLastError());
		return EScenoCommandStatus::Error;
	}

	// L'accessoire retire est conserve : c'est ce que le redo repose.
	TMap<FName, FString> Values;
	Values.Add(TEXT("accessory_id"), Occupant);

	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(Origin, EScenoEntityKind::FixtureAccessory);
	ChangeSet.AddRemovedEntity(SlotEntityId(FixtureId, Slot), Values);
	Record(ChangeSet, Origin);
	return EScenoCommandStatus::Applied;
}
