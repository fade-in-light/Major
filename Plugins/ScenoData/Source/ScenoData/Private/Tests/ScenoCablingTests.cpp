// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Scene/ScenoCableCommands.h"
#include "Scene/ScenoCabling.h"
#include "Scene/ScenoCablingCsv.h"

namespace
{
	FString MakeCablingTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Cabling") /
			FString::Printf(TEXT("cable-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	FScenoFixture MakeChainFixture(const FString& Id, int32 Universe)
	{
		FScenoFixture Fixture;
		Fixture.Id = Id;
		Fixture.Universe = Universe;
		Fixture.Address = 1;
		return Fixture;
	}

	FScenoCable MakeChainCable(const FString& From, const FString& To, const FString& Connector)
	{
		FScenoCable Cable;
		Cable.ProjectId = TEXT("project.cabling");
		Cable.FromFixture = From;
		Cable.ToFixture = To;
		Cable.Connector = Connector;
		Cable.LengthM = 5.0;
		return Cable;
	}

	bool ContainsFixture(const FScenoDmxChain& Chain, const FString& FixtureId)
	{
		return Chain.Fixtures.Contains(FixtureId);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Cabling.Chains — daisy-chain, coupure d'univers, boucle, longueur.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCablingChainsTest, "Sceno.Cabling.Chains",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoCablingChainsTest::RunTest(const FString& Parameters)
{
	// --- connecteurs --------------------------------------------------------
	TestTrue(TEXT("XLR5 = DMX"), ScenoCabling::IsDmxConnector(TEXT("XLR5")));
	TestTrue(TEXT("DMX 3 broches"), ScenoCabling::IsDmxConnector(TEXT("dmx 3")));
	TestTrue(TEXT("Schuko = puissance"), ScenoCabling::IsPowerConnector(TEXT("Schuko")));
	TestTrue(TEXT("PowerCON = puissance"), ScenoCabling::IsPowerConnector(TEXT("powerCON TRUE1")));
	TestFalse(TEXT("un cable secteur n'est pas du DMX"), ScenoCabling::IsDmxConnector(TEXT("Schuko")));
	TestFalse(TEXT("un XLR n'est pas du secteur"), ScenoCabling::IsPowerConnector(TEXT("XLR5")));

	// --- longueur -----------------------------------------------------------
	TestEqual(TEXT("500 cm = 5 m"),
		static_cast<float>(ScenoCabling::LengthBetween(FVector(0, 0, 0), FVector(500, 0, 0))),
		5.0f, 1e-4f);
	TestEqual(TEXT("diagonale 300/400 = 5 m"),
		static_cast<float>(ScenoCabling::LengthBetween(FVector(0, 0, 0), FVector(300, 400, 0))),
		5.0f, 1e-4f);

	// --- chaine simple ------------------------------------------------------
	TArray<FScenoFixture> Three;
	Three.Add(MakeChainFixture(TEXT("A"), 1));
	Three.Add(MakeChainFixture(TEXT("B"), 1));
	Three.Add(MakeChainFixture(TEXT("C"), 1));

	TArray<FScenoCable> ChainCables;
	ChainCables.Add(MakeChainCable(TEXT("A"), TEXT("B"), TEXT("XLR5")));
	ChainCables.Add(MakeChainCable(TEXT("B"), TEXT("C"), TEXT("XLR5")));

	TArray<FScenoDmxChain> Chains;
	ScenoCabling::BuildDmxChains(ChainCables, Three, Chains);
	TestEqual(TEXT("une chaine"), Chains.Num(), 1);
	if (Chains.Num() == 1)
	{
		TestEqual(TEXT("trois fixtures"), Chains[0].Fixtures.Num(), 3);
		TestEqual(TEXT("ordre du signal"), Chains[0].Fixtures[0], FString(TEXT("A")));
		TestEqual(TEXT("fin de chaine"), Chains[0].Fixtures[2], FString(TEXT("C")));
		TestEqual(TEXT("univers"), Chains[0].Universe, 1);
		TestFalse(TEXT("pas de boucle"), Chains[0].bHasLoop);
		TestFalse(TEXT("pas trop longue"), Chains[0].bTooLong);
	}

	// --- coupure par changement d'univers ----------------------------------
	TArray<FScenoFixture> MixedUniverses = Three;
	// B et C passent en univers 2 : une seule coupure, pas deux.
	MixedUniverses[1].Universe = 2;
	MixedUniverses[2].Universe = 2;

	TArray<FScenoCable> MixedCables;
	MixedCables.Add(MakeChainCable(TEXT("A"), TEXT("B"), TEXT("XLR5")));
	MixedCables.Add(MakeChainCable(TEXT("B"), TEXT("C"), TEXT("XLR5")));

	TArray<FScenoDmxChain> Split;
	ScenoCabling::BuildDmxChains(MixedCables, MixedUniverses, Split);
	TestEqual(TEXT("deux chaines apres coupure"), Split.Num(), 2);
	if (Split.Num() == 2)
	{
		TestTrue(TEXT("premiere chaine coupee"), Split[0].bHasBreak);
		TestTrue(TEXT("raison citee"), Split[0].BreakReason.Contains(TEXT("univers")));
		TestEqual(TEXT("A seule dans la premiere"), Split[0].Fixtures.Num(), 1);
		TestTrue(TEXT("B dans la seconde"), ContainsFixture(Split[1], TEXT("B")));
		TestTrue(TEXT("C dans la seconde"), ContainsFixture(Split[1], TEXT("C")));
	}

	// --- boucle -------------------------------------------------------------
	TArray<FScenoCable> LoopCables;
	LoopCables.Add(MakeChainCable(TEXT("A"), TEXT("B"), TEXT("XLR5")));
	LoopCables.Add(MakeChainCable(TEXT("B"), TEXT("C"), TEXT("XLR5")));
	LoopCables.Add(MakeChainCable(TEXT("C"), TEXT("A"), TEXT("XLR5")));
	TArray<FScenoDmxChain> Looped;
	ScenoCabling::BuildDmxChains(LoopCables, Three, Looped);
	TestTrue(TEXT("une chaine bouclee"), Looped.Num() >= 1);
	bool bSawLoop = false;
	for (const FScenoDmxChain& Chain : Looped)
	{
		bSawLoop |= Chain.bHasLoop;
	}
	TestTrue(TEXT("boucle signalee"), bSawLoop);

	// --- un cable secteur ne cree pas de chaine DMX -------------------------
	TArray<FScenoCable> PowerOnly;
	PowerOnly.Add(MakeChainCable(TEXT("A"), TEXT("B"), TEXT("Schuko")));
	TArray<FScenoDmxChain> NoSignal;
	ScenoCabling::BuildDmxChains(PowerOnly, Three, NoSignal);
	TestEqual(TEXT("aucune chaine DMX"), NoSignal.Num(), 0);

	// --- chaine trop longue -------------------------------------------------
	TArray<FScenoFixture> Many;
	TArray<FScenoCable> ManyCables;
	for (int32 Index = 0; Index < 40; ++Index)
	{
		Many.Add(MakeChainFixture(FString::Printf(TEXT("F%d"), Index), 1));
		if (Index > 0)
		{
			ManyCables.Add(MakeChainCable(
				FString::Printf(TEXT("F%d"), Index - 1), FString::Printf(TEXT("F%d"), Index), TEXT("XLR5")));
		}
	}
	TArray<FScenoDmxChain> Long;
	ScenoCabling::BuildDmxChains(ManyCables, Many, Long);
	TestEqual(TEXT("40 fixtures en une chaine"), Long.Num(), 1);
	if (Long.Num() == 1)
	{
		TestTrue(TEXT("au-dela de 32 signalee"), Long[0].bTooLong);
		TestEqual(TEXT("40 appareils"), Long[0].Fixtures.Num(), 40);
	}

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Cabling.Commands — 50 cables, longueur mesuree, undo, CSV.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCablingCommandsTest, "Sceno.Cabling.Commands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoCablingCommandsTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeCablingTestDirectory();
	const FString DatabasePath = Directory / TEXT("cabling.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoLayerRepo Layers(Database);
	FScenoFixtureRepo Fixtures(Database);
	FScenoCableRepo Cables(Database);

	FScenoProject Project;
	Project.Name = TEXT("Projet cablage");
	FScenoLayer Layer;
	Layer.Name = TEXT("Scene");
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.cabling");
	Type.Name = TEXT("PAR LED");
	Type.Footprint = 8;

	const bool bSetup = TestTrue(TEXT("projet"), Projects.Create(Project))
		&& TestTrue(TEXT("type"), Fixtures.UpsertType(Type));
	Layer.ProjectId = Project.Id;
	const bool bLayer = bSetup && TestTrue(TEXT("calque"), Layers.Create(Layer));
	if (!bLayer)
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	// 51 fixtures alignees : 50 cables de 1 m entre voisines.
	TArray<FScenoFixture> Line;
	for (int32 Index = 0; Index < 51; ++Index)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = Project.Id;
		Fixture.LayerId = Layer.Id;
		Fixture.TypeId = Type.Id;
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1;
		Fixture.Address = 1 + Index * 8;
		Fixture.Location = FVector(100.0 * Index, 0.0, 0.0);
		if (!TestTrue(TEXT("fixture inseree"), Fixtures.Insert(Fixture)))
		{
			Database.Close();
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
			return false;
		}
		Line.Add(Fixture);
	}

	FScenoChangeBus Bus;
	FScenoUndoStack Undo(Database, Bus);
	FScenoCableCommands Commands(Database, Bus);
	Commands.SetUndoStack(&Undo);

	// --- 50 cables ----------------------------------------------------------
	int32 Created = 0;
	for (int32 Index = 0; Index < 50; ++Index)
	{
		FScenoCable Cable;
		Cable.ProjectId = Project.Id;
		Cable.FromFixture = Line[Index].Id;
		Cable.ToFixture = Line[Index + 1].Id;
		Cable.Connector = TEXT("XLR5");
		// Longueur 0 : mesuree sur les positions (1 m entre voisines).
		if (Commands.CreateCable(Cable, EScenoChangeOrigin::Listing, Error) == EScenoCommandStatus::Applied)
		{
			++Created;
		}
	}
	TestEqual(TEXT("50 cables saisis"), Created, 50);

	TArray<FScenoCable> Stored;
	TestEqual(TEXT("50 cables en base"), Cables.ListByProject(Project.Id, Stored), 50);
	TestEqual(TEXT("longueur mesuree : 1 m"), static_cast<float>(Stored[0].LengthM), 1.0f, 1e-4f);
	TestEqual(TEXT("une entree d'undo par cable"), Undo.NumUndo(), 50);

	// --- refus --------------------------------------------------------------
	FScenoCable Duplicate;
	Duplicate.ProjectId = Project.Id;
	Duplicate.FromFixture = Line[0].Id;
	Duplicate.ToFixture = Line[1].Id;
	Duplicate.Connector = TEXT("XLR5");
	TestEqual(TEXT("doublon refuse"),
		Commands.CreateCable(Duplicate, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Conflict);

	FScenoCable SelfLoop;
	SelfLoop.ProjectId = Project.Id;
	SelfLoop.FromFixture = Line[0].Id;
	SelfLoop.ToFixture = Line[0].Id;
	SelfLoop.Connector = TEXT("XLR5");
	TestEqual(TEXT("cable sur soi-meme refuse"),
		Commands.CreateCable(SelfLoop, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	FScenoCable Ghost;
	Ghost.ProjectId = Project.Id;
	Ghost.FromFixture = TEXT("fixture.absente");
	Ghost.ToFixture = Line[1].Id;
	Ghost.Connector = TEXT("XLR5");
	TestEqual(TEXT("extremite inconnue"),
		Commands.CreateCable(Ghost, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::NotFound);

	// --- chaine complete ----------------------------------------------------
	TArray<FScenoFixture> AllFixtures;
	Fixtures.ListByProject(Project.Id, AllFixtures);
	TArray<FScenoCable> AllCables;
	Cables.ListByProject(Project.Id, AllCables);
	TArray<FScenoDmxChain> Chains;
	ScenoCabling::BuildDmxChains(AllCables, AllFixtures, Chains);
	TestEqual(TEXT("une seule chaine sur 51 fixtures"), Chains.Num(), 1);
	if (Chains.Num() == 1)
	{
		TestEqual(TEXT("51 appareils"), Chains[0].Fixtures.Num(), 51);
		TestTrue(TEXT("chaine trop longue signalee"), Chains[0].bTooLong);
		TestFalse(TEXT("pas de boucle"), Chains[0].bHasLoop);
	}

	// --- notes et longueur, undo -------------------------------------------
	TestEqual(TEXT("notes ecrites"),
		Commands.SetNotes(Stored[0].Id, TEXT("tendu; proche du praticable"), EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("longueur refusee a 0"),
		Commands.SetLength(Stored[0].Id, 0.0, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);
	TestEqual(TEXT("longueur allongee"),
		Commands.SetLength(Stored[0].Id, 7.5, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	FScenoCable Reload;
	TestTrue(TEXT("cable relu"), Cables.GetById(Stored[0].Id, Reload));
	TestEqual(TEXT("7,5 m"), static_cast<float>(Reload.LengthM), 7.5f, 1e-4f);
	TestTrue(TEXT("undo de la longueur"), Undo.Undo(Error));
	TestTrue(TEXT("relecture apres undo"), Cables.GetById(Stored[0].Id, Reload));
	TestEqual(TEXT("longueur d'origine"), static_cast<float>(Reload.LengthM), 1.0f, 1e-4f);

	// --- CSV ---------------------------------------------------------------
	const FString Csv = ScenoCablingCsv::Build(Database, Project.Id);
	TestTrue(TEXT("section circuits"), Csv.Contains(TEXT("Circuits")));
	TestTrue(TEXT("section cables"), Csv.Contains(TEXT("Cables")));
	TestTrue(TEXT("section chaines"), Csv.Contains(TEXT("Chaines DMX")));
	TestTrue(TEXT("une ligne de cable"), Csv.Contains(TEXT("XLR5")));
	TestTrue(TEXT("notes echappees"), Csv.Contains(TEXT("\"tendu; proche du praticable\"")));
	TestTrue(TEXT("univers de la chaine"), Csv.Contains(TEXT("51 -> ")) || Csv.Contains(TEXT(" -> ")));
	TestTrue(TEXT("chaine trop longue signalee"), Csv.Contains(TEXT("trop longue")));
	TestEqual(TEXT("retours chariot Windows"), Csv.Contains(TEXT("\r\n")), true);

	// --- suppression et undo ------------------------------------------------
	TestEqual(TEXT("cable supprime"),
		Commands.DeleteCable(Stored[0].Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestFalse(TEXT("cable absent"), Cables.GetById(Stored[0].Id, Reload));
	if (TestTrue(TEXT("undo de la suppression"), Undo.Undo(Error)))
	{
		FScenoCable Restored;
		if (TestTrue(TEXT("cable restaure"), Cables.GetById(Stored[0].Id, Restored)))
		{
			TestEqual(TEXT("connecteur restaure"), Restored.Connector, FString(TEXT("XLR5")));
			TestEqual(TEXT("notes restaurees"), Restored.Notes, FString(TEXT("tendu; proche du praticable")));
		}
	}

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
