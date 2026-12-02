// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoAccessoryWorkspace.h"

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoAccessoryRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Scene/ScenoAccessoryCommands.h"

FScenoAccessoryWorkspace::FScenoAccessoryWorkspace() = default;
FScenoAccessoryWorkspace::~FScenoAccessoryWorkspace() = default;

FString FScenoAccessoryWorkspace::KindLabel(EScenoAccessoryKind Kind)
{
	switch (Kind)
	{
	case EScenoAccessoryKind::Gobo: return TEXT("gobo");
	case EScenoAccessoryKind::Gel: return TEXT("gélatine");
	case EScenoAccessoryKind::Diffuser: return TEXT("diffuseur");
	case EScenoAccessoryKind::Iris: return TEXT("iris");
	}
	return TEXT("accessoire");
}

double FScenoAccessoryWorkspace::KelvinAt6500(double MiredShift)
{
	// Une source a 6500 K vaut 153,85 mired ; le virage s'ajoute en mired, la temperature
	// baisse quand le mired monte (plus chaud).
	const double BaseMired = 1.0e6 / 6500.0;
	const double Mired = BaseMired + MiredShift;
	return Mired > 1.0 ? 1.0e6 / Mired : 6500.0;
}

FString FScenoAccessoryWorkspace::Describe(const FScenoAccessory& Accessory)
{
	FString Text = FString::Printf(TEXT("%.0f %% · %.0f K"),
		Accessory.Transmission * 100.0, KelvinAt6500(Accessory.MiredShift));

	if (Accessory.Kind == EScenoAccessoryKind::Diffuser && Accessory.AngleDegrees > 0.0)
	{
		Text += FString::Printf(TEXT(" · %.0f°"), Accessory.AngleDegrees);
	}
	return Text;
}

bool FScenoAccessoryWorkspace::Open(const FString& DatabasePath, const FString& ProjectName,
	bool bSeedDemo, FString& OutError)
{
	Close();

	const FString Directory = FPaths::GetPath(DatabasePath);
	if (!Directory.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*Directory, true);
	}

	Database = MakeUnique<FScenoDatabase>();
	if (!Database->Open(DatabasePath, OutError))
	{
		Database.Reset();
		return false;
	}

	Bus = MakeUnique<FScenoChangeBus>();
	UndoStack = MakeUnique<FScenoUndoStack>(*Database, *Bus);
	Commands = MakeUnique<FScenoAccessoryCommands>(*Database, *Bus);
	Commands->SetUndoStack(UndoStack.Get());

	FScenoProjectRepo Projects(*Database);
	TArray<FScenoProject> Existing = Projects.List();
	if (Existing.Num() == 0)
	{
		FScenoProject Project;
		Project.Name = ProjectName;
		if (!Projects.Create(Project))
		{
			OutError = TEXT("creation du projet impossible");
			Close();
			return false;
		}
		ProjectId = Project.Id;
	}
	else
	{
		ProjectId = Existing[0].Id;
	}

	if (bSeedDemo && !SeedDemo(OutError))
	{
		Close();
		return false;
	}

	Refresh();
	Status = FString::Printf(TEXT("Projet « %s » ouvert"), *ProjectName);
	return true;
}

void FScenoAccessoryWorkspace::Close()
{
	Data = FScenoAccessoryPanelData();
	Commands.Reset();
	UndoStack.Reset();
	Bus.Reset();
	Database.Reset();
	ProjectId.Reset();
}

bool FScenoAccessoryWorkspace::EnsureFixtureType(FString& OutError)
{
	FScenoFixtureRepo Fixtures(*Database);
	FScenoFixtureTypeRow Existing;
	if (Fixtures.GetType(TEXT("type.par"), Existing))
	{
		return true;
	}

	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.par");
	Type.Name = TEXT("PAR 64");
	Type.Manufacturer = TEXT("Générique");
	Type.Footprint = 6;
	Type.ModesJson = TEXT("[{ \"name\": \"Basic\", \"footprint\": 6 }]");
	if (!Fixtures.UpsertType(Type))
	{
		OutError = TEXT("type de demonstration impossible a creer");
		return false;
	}
	return true;
}

bool FScenoAccessoryWorkspace::SeedDemo(FString& OutError)
{
	FScenoAccessoryRepo Accessories(*Database);
	if (Accessories.ListByProject(ProjectId).Num() > 0)
	{
		return true;
	}

	if (!EnsureFixtureType(OutError))
	{
		return false;
	}

	FScenoLayerRepo Layers(*Database);
	FScenoLayer Layer;
	Layer.ProjectId = ProjectId;
	Layer.Name = TEXT("Face");
	Layers.Create(Layer);

	FScenoFixtureRepo Fixtures(*Database);
	TArray<FString> FixtureIds;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = ProjectId;
		Fixture.LayerId = Layer.Id;
		Fixture.TypeId = TEXT("type.par");
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1;
		Fixture.Address = 1 + Index * 8;
		Fixture.Location = FVector(Index * 300.0, 0.0, 500.0);
		if (!Fixtures.Insert(Fixture))
		{
			OutError = TEXT("fixture de demonstration impossible a creer");
			return false;
		}
		FixtureIds.Add(Fixture.Id);
	}

	struct FSeed
	{
		EScenoAccessoryKind Kind;
		const TCHAR* Name;
		const TCHAR* Reference;
		double Transmission;
		double Mired;
		double Angle;
		const TCHAR* Image;
	};

	const FSeed Seeds[] = {
		{ EScenoAccessoryKind::Gobo, TEXT("Breakup 3"), TEXT("R311"), 0.7, 0.0, 0.0, TEXT("gobo.breakup") },
		{ EScenoAccessoryKind::Gel, TEXT("1/2 CTB"), TEXT("L201"), 0.5, -68.0, 0.0, TEXT("") },
		{ EScenoAccessoryKind::Diffuser, TEXT("Frost 40°"), TEXT("D40"), 0.85, 0.0, 40.0, TEXT("") },
	};

	TArray<FString> AccessoryIds;
	for (const FSeed& Seed : Seeds)
	{
		FScenoAccessory Accessory;
		Accessory.ProjectId = ProjectId;
		Accessory.Kind = Seed.Kind;
		Accessory.Name = Seed.Name;
		Accessory.Reference = Seed.Reference;
		Accessory.Transmission = Seed.Transmission;
		Accessory.MiredShift = Seed.Mired;
		Accessory.AngleDegrees = Seed.Angle;
		Accessory.Image = Seed.Image;

		FString Error;
		if (Commands->CreateAccessory(Accessory, EScenoChangeOrigin::System, Error) != EScenoCommandStatus::Applied)
		{
			OutError = Error;
			return false;
		}
		AccessoryIds.Add(Accessory.Id);
	}

	// Une fixture portant deux accessoires : le panneau montre tout de suite un usage reel.
	FString Error;
	Commands->AssignToFixture(FixtureIds[0], 1, AccessoryIds[0], EScenoChangeOrigin::System, Error);
	Commands->AssignToFixture(FixtureIds[0], 2, AccessoryIds[1], EScenoChangeOrigin::System, Error);
	Commands->AssignToFixture(FixtureIds[1], 1, AccessoryIds[2], EScenoChangeOrigin::System, Error);
	return true;
}

const FScenoAccessoryPanelData& FScenoAccessoryWorkspace::Refresh()
{
	Data = FScenoAccessoryPanelData();
	if (!Database.IsValid())
	{
		return Data;
	}

	FScenoAccessoryRepo Accessories(*Database);
	FScenoFixtureRepo Fixtures(*Database);

	TArray<FScenoFixture> ProjectFixtures;
	Fixtures.ListByProject(ProjectId, ProjectFixtures);

	TMap<FString, int32> UsedByFixture;
	for (const FScenoFixture& Fixture : ProjectFixtures)
	{
		const int32 Used = Accessories.ListForFixture(Fixture.Id).Num();
		UsedByFixture.Add(Fixture.Id, Used);
		Data.AssignedSlots += Used;
		if (Used > 0)
		{
			++Data.FixturesWithAccessory;
		}

		FScenoFixtureTypeRow TypeRow;
		const bool bKnownType = Fixtures.GetType(Fixture.TypeId, TypeRow);

		FScenoAccessoryFixtureChoice Choice;
		Choice.Id = Fixture.Id;
		Choice.UsedSlots = Used;
		Choice.Label = FString::Printf(TEXT("%s · U%d/%d · %d/%d"),
			bKnownType ? *TypeRow.Name : *Fixture.TypeId,
			Fixture.Universe, Fixture.Address, Used, FScenoAccessoryRepo::NumSlots);
		Data.Fixtures.Add(Choice);
	}

	for (const FScenoAccessory& Accessory : Accessories.ListByProject(ProjectId))
	{
		FScenoAccessoryPanelRow Row;
		Row.Id = Accessory.Id;
		Row.Name = Accessory.Name;
		Row.Kind = KindLabel(Accessory.Kind);
		Row.Reference = Accessory.Reference;
		Row.Details = Describe(Accessory);
		Row.Uses = Accessories.CountFixtureUses(Accessory.Id);
		Data.Rows.Add(Row);
	}

	Data.AccessoryCount = Data.Rows.Num();
	return Data;
}

bool FScenoAccessoryWorkspace::CreateAccessory(EScenoAccessoryKind Kind, const FString& Name,
	const FString& Reference, double Transmission, double MiredShift, double AngleDegrees,
	FString& OutError)
{
	if (!Commands.IsValid())
	{
		OutError = TEXT("aucun projet ouvert");
		return false;
	}

	FScenoAccessory Accessory;
	Accessory.ProjectId = ProjectId;
	Accessory.Kind = Kind;
	Accessory.Name = Name;
	Accessory.Reference = Reference;
	Accessory.Transmission = Transmission;
	Accessory.MiredShift = MiredShift;
	Accessory.AngleDegrees = AngleDegrees;

	const EScenoCommandStatus Result =
		Commands->CreateAccessory(Accessory, EScenoChangeOrigin::System, OutError);
	Refresh();
	if (Result != EScenoCommandStatus::Applied)
	{
		Status = FString::Printf(TEXT("Refusé : %s"), *OutError);
		return false;
	}

	Status = FString::Printf(TEXT("« %s » ajouté à la bibliothèque"), *Accessory.Name);
	return true;
}

bool FScenoAccessoryWorkspace::Assign(const FString& AccessoryId, int32 Slot,
	const FString& FixtureId, FString& OutError)
{
	if (!Commands.IsValid())
	{
		OutError = TEXT("aucun projet ouvert");
		return false;
	}

	const EScenoCommandStatus Result = Commands->AssignToFixture(FixtureId, Slot, AccessoryId,
		EScenoChangeOrigin::System, OutError);
	Refresh();
	if (Result != EScenoCommandStatus::Applied)
	{
		Status = FString::Printf(TEXT("Refusé : %s"), *OutError);
		return false;
	}

	Status = FString::Printf(TEXT("Accessoire posé sur l'emplacement %d"), Slot);
	return true;
}

bool FScenoAccessoryWorkspace::ClearSlot(int32 Slot, const FString& FixtureId, FString& OutError)
{
	if (!Commands.IsValid())
	{
		OutError = TEXT("aucun projet ouvert");
		return false;
	}

	const EScenoCommandStatus Result = Commands->ClearFixtureSlot(FixtureId, Slot,
		EScenoChangeOrigin::System, OutError);
	Refresh();
	if (Result != EScenoCommandStatus::Applied)
	{
		Status = FString::Printf(TEXT("Refusé : %s"), *OutError);
		return false;
	}

	Status = FString::Printf(TEXT("Emplacement %d vidé"), Slot);
	return true;
}

bool FScenoAccessoryWorkspace::DeleteAccessory(const FString& AccessoryId, FString& OutError)
{
	if (!Commands.IsValid())
	{
		OutError = TEXT("aucun projet ouvert");
		return false;
	}

	const EScenoCommandStatus Result = Commands->DeleteAccessory(AccessoryId,
		EScenoChangeOrigin::System, OutError);
	Refresh();
	if (Result != EScenoCommandStatus::Applied)
	{
		Status = FString::Printf(TEXT("Refusé : %s"), *OutError);
		return false;
	}

	Status = TEXT("Fiche supprimée de la bibliothèque");
	return true;
}
