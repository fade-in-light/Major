// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoCommand.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Patch/ScenoPatchAllocator.h"
#include "Repo/ScenoTypeModes.h"

#include "Repo/ScenoProjectRepo.h"
#include "Repo/ScenoLayerRepo.h"

namespace
{
	FString MakePatchTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Patch") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	void CleanupPatchTestDirectory(const FString& Directory)
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	/** Projet + calque + type de footprint 16 + fixtures aux adresses demandees. */
	bool CreatePatchBase(FScenoDatabase& Database, FString& OutProjectId,
		const TArray<int32>& Addresses, TArray<FScenoFixture>& OutFixtures, FString& OutError)
	{
		FScenoProjectRepo Projects(Database);
		FScenoProject Project;
		Project.Name = TEXT("Projet patch");
		if (!Projects.Create(Project))
		{
			OutError = TEXT("projet impossible");
			return false;
		}
		OutProjectId = Project.Id;

		FScenoLayerRepo Layers(Database);
		FScenoLayer Layer;
		Layer.ProjectId = Project.Id;
		Layer.Name = TEXT("Scene");
		if (!Layers.Create(Layer))
		{
			OutError = TEXT("calque impossible");
			return false;
		}

		FScenoFixtureRepo Fixtures(Database);
		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.patch.test");
		Type.Name = TEXT("Fixture patch");
		Type.Manufacturer = TEXT("Sceno Test");
		Type.Footprint = 16;
		Type.ModesJson = TEXT("[{\"name\":\"Basic\",\"footprint\":16}]");
		if (!Fixtures.UpsertType(Type))
		{
			OutError = TEXT("type impossible");
			return false;
		}

		for (const int32 Address : Addresses)
		{
			FScenoFixture Fixture;
			Fixture.ProjectId = Project.Id;
			Fixture.LayerId = Layer.Id;
			Fixture.TypeId = Type.Id;
			Fixture.DmxMode = TEXT("Basic");
			Fixture.Universe = 1;
			Fixture.Address = Address;
			if (!Fixtures.Insert(Fixture))
			{
				OutError = TEXT("fixture impossible");
				return false;
			}
			OutFixtures.Add(Fixture);
		}
		return true;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Patch.Allocator — premier trou libre, bornes, chevauchements.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPatchAllocatorTest, "Sceno.Patch.Allocator",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoPatchAllocatorTest::RunTest(const FString& Parameters)
{
	FScenoPatchAllocator Allocator;
	TestEqual(TEXT("etendue par defaut : premier univers"), Allocator.GetFirstUniverse(), 1);
	TestEqual(TEXT("etendue par defaut : dernier univers"), Allocator.GetLastUniverse(), 8);

	// Deux footprints de 16 : 1/1 puis 1/17, sans trou.
	int32 Universe = 0;
	int32 Address = 0;
	TestTrue(TEXT("premiere place"), Allocator.FindFree(16, Universe, Address));
	TestEqual(TEXT("premier univers"), Universe, 1);
	TestEqual(TEXT("premiere adresse"), Address, 1);
	TestTrue(TEXT("seconde place"), Allocator.FindFree(16, Universe, Address));
	TestEqual(TEXT("adresse suivante"), Address, 17);

	// Un trou de 4 canaux en 1/5 doit etre reutilise par une demande de 4.
	FScenoPatchAllocator GapAllocator;
	GapAllocator.Occupy(1, 1, 4);
	GapAllocator.Occupy(1, 9, 8);
	TestTrue(TEXT("trou trouve"), GapAllocator.FindFree(4, Universe, Address, false));
	TestEqual(TEXT("trou a l'adresse 5"), Address, 5);
	TestFalse(TEXT("place deja occupee refusee"), GapAllocator.IsFree(1, 5, 8));

	// Footprint 0 ou negatif : une seule place.
	FScenoPatchAllocator ZeroAllocator;
	TestTrue(TEXT("footprint 0 place"), ZeroAllocator.FindFree(0, Universe, Address));
	TestEqual(TEXT("footprint 0 = 1 canal"), Address, 1);
	TestTrue(TEXT("canal suivant"), ZeroAllocator.FindFree(0, Universe, Address));
	TestEqual(TEXT("deuxieme place"), Address, 2);
	TestTrue(TEXT("place prise apres occupation"), !ZeroAllocator.IsFree(1, 1, 0));

	// Fin d'univers : 500 + 16 deborde, donc univers suivant.
	FScenoPatchAllocator EdgeAllocator(1, 1);
	TestTrue(TEXT("occupation jusqu'a 499"), EdgeAllocator.Occupy(1, 1, 499));
	TestTrue(TEXT("place a 500..512"), EdgeAllocator.IsFree(1, 500, 13));
	TestTrue(TEXT("la suivante deborde"), !EdgeAllocator.FindFree(16, Universe, Address, false));
	TestEqual(TEXT("univers suivant introuvable si hors etendue"), Address, 0);

	// Univers plein -> suivant ; tout plein -> echec explicite.
	FScenoPatchAllocator FullAllocator(1, 2);
	for (int32 Index = 0; Index < 32; ++Index)
	{
		FullAllocator.Occupy(1, 1 + Index * 16, 16);
	}
	TestTrue(TEXT("univers 2 disponible"), FullAllocator.FindFree(16, Universe, Address));
	TestEqual(TEXT("bascule sur l'univers 2"), Universe, 2);
	for (int32 Index = 0; Index < 32; ++Index)
	{
		FullAllocator.Occupy(2, 1 + Index * 16, 16);
	}
	TestFalse(TEXT("etendue pleine refusee"), FullAllocator.FindFree(16, Universe, Address));

	// AutoPatch : ordre conserve, attribution sequentielle.
	TArray<FScenoPatchSlot> Requests;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FScenoPatchSlot Slot;
		Slot.FixtureId = FString::Printf(TEXT("fx-%d"), Index);
		Slot.Footprint = 16;
		Requests.Add(Slot);
	}
	FScenoPatchAllocator AutoAllocator;
	const TArray<FScenoPatchAssignment> Assignments = AutoAllocator.AutoPatch(Requests);
	TestEqual(TEXT("une attribution par demande"), Assignments.Num(), 3);
	if (Assignments.Num() == 3)
	{
		TestEqual(TEXT("ordre conserve"), Assignments[0].FixtureId, FString(TEXT("fx-0")));
		TestEqual(TEXT("premiere adresse"), Assignments[0].Address, 1);
		TestEqual(TEXT("deuxieme adresse"), Assignments[1].Address, 17);
		TestEqual(TEXT("troisieme adresse"), Assignments[2].Address, 33);
		TestTrue(TEXT("toutes attribuees"), Assignments[0].bAssigned && Assignments[1].bAssigned && Assignments[2].bAssigned);
	}

	// Conflits : partiels et identiques.
	TArray<FScenoPatchSlot> Clashing;
	FScenoPatchSlot A; A.FixtureId = TEXT("b"); A.Universe = 1; A.Address = 1; A.Footprint = 16;
	FScenoPatchSlot B; B.FixtureId = TEXT("a"); B.Universe = 1; B.Address = 8; B.Footprint = 16;
	FScenoPatchSlot C; C.FixtureId = TEXT("c"); C.Universe = 1; C.Address = 100; C.Footprint = 16;
	Clashing.Add(A); Clashing.Add(B); Clashing.Add(C);
	const TArray<FString> Found = FScenoPatchAllocator::Conflicts(Clashing);
	TestEqual(TEXT("deux fixtures en conflit"), Found.Num(), 2);
	if (Found.Num() == 2)
	{
		TestEqual(TEXT("tri alphabetique"), Found[0], FString(TEXT("a")));
		TestEqual(TEXT("seconde fixture"), Found[1], FString(TEXT("b")));
	}
	TestFalse(TEXT("adresses disjointes"), FScenoPatchAllocator::Overlaps(1, 16, 17, 16));
	TestTrue(TEXT("chevauchement partiel"), FScenoPatchAllocator::Overlaps(1, 16, 8, 16));

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Patch.AutoPatch — renumérotation en une transaction, annulable.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPatchAutoPatchTest, "Sceno.Patch.AutoPatch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoPatchAutoPatchTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakePatchTestDirectory(TEXT("AutoPatch"));
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("patch.db"), Error)))
	{
		CleanupPatchTestDirectory(Directory);
		return false;
	}

	FString ProjectId;
	TArray<FScenoFixture> Fixtures;
	if (!TestTrue(TEXT("base de test prete"),
		CreatePatchBase(Database, ProjectId, { 1, 100, 200 }, Fixtures, Error)))
	{
		Database.Close();
		CleanupPatchTestDirectory(Directory);
		return false;
	}

	FScenoChangeBus Bus;
	FScenoUndoStack Undo(Database, Bus);
	FScenoFixtureCommands Commands(Database, Bus);
	Commands.SetUndoStack(&Undo);

	TestEqual(TEXT("patch auto applique"),
		static_cast<int32>(Commands.AutoPatch(ProjectId, 1, 8, EScenoChangeOrigin::Patch, Error)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	TestEqual(TEXT("une seule transaction annulable"), Undo.NumUndo(), 1);

	FScenoFixtureRepo Repo(Database);
	TArray<FScenoFixture> After;
	Repo.ListByProject(ProjectId, After);
	TArray<int32> Addresses;
	for (const FScenoFixture& Fixture : After)
	{
		Addresses.Add(Fixture.Address);
		TestEqual(TEXT("tout reste sur l'univers 1"), Fixture.Universe, 1);
	}
	Addresses.Sort();
	TestEqual(TEXT("trois fixtures"), Addresses.Num(), 3);
	if (Addresses.Num() == 3)
	{
		TestEqual(TEXT("premiere adresse compacte"), Addresses[0], 1);
		TestEqual(TEXT("deuxieme adresse compacte"), Addresses[1], 17);
		TestEqual(TEXT("troisieme adresse compacte"), Addresses[2], 33);
	}

	// Un Ctrl+Z rend les adresses precedentes, en bloc.
	TestTrue(TEXT("annulation"), Undo.Undo(Error));
	TArray<int32> Restored;
	After.Reset();
	Repo.ListByProject(ProjectId, After);
	for (const FScenoFixture& Fixture : After)
	{
		Restored.Add(Fixture.Address);
	}
	Restored.Sort();
	TestEqual(TEXT("trois adresses d'origine"), Restored.Num(), 3);
	if (Restored.Num() == 3)
	{
		TestEqual(TEXT("adresse 1 restauree"), Restored[0], 1);
		TestEqual(TEXT("adresse 100 restauree"), Restored[1], 100);
		TestEqual(TEXT("adresse 200 restauree"), Restored[2], 200);
	}

	Database.Close();
	CleanupPatchTestDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Patch.ModeFootprint — le footprint vient du mode porte, pas du type.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPatchModeFootprintTest, "Sceno.Patch.ModeFootprint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoPatchModeFootprintTest::RunTest(const FString& Parameters)
{
	const FString ModesJson = TEXT("[{\"name\":\"Basic\",\"footprint\":16},{\"name\":\"Extended\",\"footprint\":24}]");

	TestEqual(TEXT("footprint du mode Basic"), ScenoTypeModes::FootprintForMode(ModesJson, TEXT("Basic")), 16);
	TestEqual(TEXT("footprint du mode Extended"), ScenoTypeModes::FootprintForMode(ModesJson, TEXT("Extended")), 24);
	TestEqual(TEXT("recherche insensible a la casse"),
		ScenoTypeModes::FootprintForMode(ModesJson, TEXT("extended")), 24);
	TestEqual(TEXT("mode absent signale"),
		ScenoTypeModes::FootprintForMode(ModesJson, TEXT("Ghost")), INDEX_NONE);
	TestEqual(TEXT("premier footprint"), ScenoTypeModes::FirstFootprint(ModesJson), 16);
	TestEqual(TEXT("premier nom"), ScenoTypeModes::FirstModeName(ModesJson), FString(TEXT("Basic")));
	TestEqual(TEXT("nombre de modes"), ScenoTypeModes::CountModes(ModesJson), 2);
	TestEqual(TEXT("JSON vide"), ScenoTypeModes::FootprintForMode(FString(), TEXT("Basic")), INDEX_NONE);

	// Repli : mode inconnu -> footprint du type ; type inconnu -> 0 (1 canal a l'allocation).
	TestEqual(TEXT("repli sur le type"), ScenoTypeModes::ResolveFootprint(ModesJson, TEXT("Ghost"), 16), 16);
	TestEqual(TEXT("mode connu ignore le repli"), ScenoTypeModes::ResolveFootprint(ModesJson, TEXT("Extended"), 16), 24);
	TestEqual(TEXT("aucun type : footprint nul"), ScenoTypeModes::ResolveFootprint(FString(), TEXT("Basic"), 0), 0);

	// Bout en bout : trois fixtures, trois modes, un mode inconnu.
	const FString Directory = MakePatchTestDirectory(TEXT("ModeFootprint"));
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("patch.db"), Error)))
	{
		CleanupPatchTestDirectory(Directory);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Projet modes");
	TestTrue(TEXT("projet cree"), Projects.Create(Project));

	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	Layer.ProjectId = Project.Id;
	Layer.Name = TEXT("Scene");
	TestTrue(TEXT("calque cree"), Layers.Create(Layer));

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.modes.test");
	Type.Name = TEXT("Fixture multi-mode");
	Type.Manufacturer = TEXT("Sceno Test");
	Type.Footprint = 16;
	Type.ModesJson = ModesJson;
	TestTrue(TEXT("type ecrit"), Fixtures.UpsertType(Type));

	const TCHAR* FixtureModes[] = { TEXT("Basic"), TEXT("Extended"), TEXT("Ghost") };
	const int32 StartAddresses[] = { 1, 100, 200 };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = Project.Id;
		Fixture.LayerId = Layer.Id;
		Fixture.TypeId = Type.Id;
		Fixture.DmxMode = FixtureModes[Index];
		Fixture.Universe = 1;
		Fixture.Address = StartAddresses[Index];
		TestTrue(TEXT("fixture ecrite"), Fixtures.Insert(Fixture));
	}

	FScenoChangeBus Bus;
	FScenoUndoStack Undo(Database, Bus);
	FScenoFixtureCommands Commands(Database, Bus);
	Commands.SetUndoStack(&Undo);
	TestEqual(TEXT("patch auto applique"),
		static_cast<int32>(Commands.AutoPatch(Project.Id, 1, 8, EScenoChangeOrigin::Patch, Error)),
		static_cast<int32>(EScenoCommandStatus::Applied));

	TArray<FScenoFixture> After;
	Fixtures.ListByProject(Project.Id, After);
	TArray<int32> Addresses;
	for (const FScenoFixture& Fixture : After)
	{
		Addresses.Add(Fixture.Address);
	}
	Addresses.Sort();
	TestEqual(TEXT("trois fixtures renumerotees"), Addresses.Num(), 3);
	if (Addresses.Num() == 3)
	{
		TestEqual(TEXT("Basic occupe 16 canaux"), Addresses[0], 1);
		TestEqual(TEXT("Extended occupe 24 canaux"), Addresses[1], 17);
		TestEqual(TEXT("mode inconnu retombe sur 16 canaux"), Addresses[2], 41);
	}

	Database.Close();
	CleanupPatchTestDirectory(Directory);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
