// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoPowerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Scene/ScenoPowerCommands.h"
#include "Scene/ScenoPowerModel.h"

namespace
{
	FString MakePowerTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Power") /
			FString::Printf(TEXT("power-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	FScenoPowerLoad Load(double Watts)
	{
		FScenoPowerLoad Result;
		Result.FixtureId = FString::Printf(TEXT("fixture.%d"), FMath::RoundToInt(Watts));
		Result.Watts = Watts;
		return Result;
	}

	FScenoCircuit MakeCircuit()
	{
		FScenoCircuit Circuit;
		Circuit.Name = TEXT("Pupitre 1");
		Circuit.Phase = TEXT("L1");
		Circuit.Voltage = 230.0;
		Circuit.BreakerAmps = 16.0;
		Circuit.CosPhi = 0.95;
		return Circuit;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Power.Model — P = U·I·cosφ, marge, seuils.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPowerModelTest, "Sceno.Power.Model",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoPowerModelTest::RunTest(const FString& Parameters)
{
	// --- cas connu : 2185 W sur 230 V / cosφ 0,95 = 10 A exactement ----------
	TestEqual(TEXT("2185 W -> 10 A"), static_cast<float>(ScenoPower::AmpsFromWatts(2185.0, 230.0, 0.95)),
		10.0f, 1e-4f);
	TestEqual(TEXT("10 A -> 2185 W"), static_cast<float>(ScenoPower::WattsFromAmps(10.0, 230.0, 0.95)),
		2185.0f, 1e-3f);

	// 80 % de 16 A = 12,8 A = 2796,8 W : la marge de tournee.
	TestEqual(TEXT("charge recommandee"), static_cast<float>(ScenoPower::RecommendedWatts(230.0, 16.0, 0.95)),
		2796.8f, 1e-2f);

	const FScenoCircuit Circuit = MakeCircuit();

	// --- 6 x 575 W : 3450 W -> 15,79 A -> au-dela de la marge, sous le disjoncteur
	TArray<FScenoPowerLoad> Six;
	for (int32 Index = 0; Index < 6; ++Index)
	{
		Six.Add(Load(575.0));
	}
	const FScenoCircuitLoad SixLoad = ScenoPower::Evaluate(Circuit, Six);
	TestEqual(TEXT("6 fixtures comptees"), SixLoad.FixtureCount, 6);
	TestEqual(TEXT("puissance totale"), static_cast<float>(SixLoad.Watts), 3450.0f, 1e-2f);
	TestEqual(TEXT("courant"), static_cast<float>(SixLoad.Amps), 15.7895f, 1e-3f);
	TestEqual(TEXT("charge relative"), static_cast<float>(SixLoad.LoadRatio), 0.98684f, 1e-4f);
	TestEqual(TEXT("avertissement, pas surcharge"),
		static_cast<int32>(SixLoad.Status), static_cast<int32>(EScenoCircuitStatus::Warning));

	// --- 7 x 575 W : 4025 W -> 18,42 A -> disjonction -----------------------
	TArray<FScenoPowerLoad> Seven = Six;
	Seven.Add(Load(575.0));
	const FScenoCircuitLoad SevenLoad = ScenoPower::Evaluate(Circuit, Seven);
	TestEqual(TEXT("4025 W"), static_cast<float>(SevenLoad.Watts), 4025.0f, 1e-2f);
	TestEqual(TEXT("courant de surcharge"), static_cast<float>(SevenLoad.Amps), 18.4211f, 1e-3f);
	TestEqual(TEXT("surcharge"),
		static_cast<int32>(SevenLoad.Status), static_cast<int32>(EScenoCircuitStatus::Overload));

	// --- seuils exacts ------------------------------------------------------
	const FScenoCircuitLoad UnderMargin = ScenoPower::Evaluate(Circuit, { Load(2796.8 - 5.0) });
	TestEqual(TEXT("juste sous la marge"),
		static_cast<int32>(UnderMargin.Status), static_cast<int32>(EScenoCircuitStatus::Ok));
	const FScenoCircuitLoad OverMargin = ScenoPower::Evaluate(Circuit, { Load(2796.8 + 5.0) });
	TestEqual(TEXT("juste au-dessus de la marge"),
		static_cast<int32>(OverMargin.Status), static_cast<int32>(EScenoCircuitStatus::Warning));

	// --- puissance inconnue : comptee, mais signalee ------------------------
	TArray<FScenoPowerLoad> Mixed;
	Mixed.Add(Load(1000.0));
	Mixed.Add(Load(0.0));
	const FScenoCircuitLoad MixedLoad = ScenoPower::Evaluate(Circuit, Mixed);
	TestEqual(TEXT("deux fixtures"), MixedLoad.FixtureCount, 2);
	TestEqual(TEXT("seule la puissance connue compte"), static_cast<float>(MixedLoad.Watts), 1000.0f, 1e-3f);
	TestEqual(TEXT("une puissance inconnue signalee"), MixedLoad.UnratedFixtureIds.Num(), 1);

	// --- circuit vide et valeurs absurdes ----------------------------------
	const FScenoCircuitLoad EmptyLoad = ScenoPower::Evaluate(Circuit, {});
	TestEqual(TEXT("circuit vide"), static_cast<int32>(EmptyLoad.Status),
		static_cast<int32>(EScenoCircuitStatus::Empty));

	FScenoCircuit BrokenCircuit = MakeCircuit();
	BrokenCircuit.Voltage = 0.0;
	const FScenoCircuitLoad BrokenLoad = ScenoPower::Evaluate(BrokenCircuit, Six);
	TestEqual(TEXT("tension nulle : courant nul plutot qu'infini"),
		static_cast<float>(BrokenLoad.Amps), 0.0f, 1e-6f);

	// --- resume -------------------------------------------------------------
	TArray<FScenoCircuitLoad> Loads;
	Loads.Add(ScenoPower::Evaluate(Circuit, Six));
	Loads.Add(ScenoPower::Evaluate(Circuit, Seven));
	const ScenoPower::FScenoPowerSummary Summary = ScenoPower::Summarize(Loads);
	TestEqual(TEXT("deux circuits"), Summary.CircuitCount, 2);
	TestEqual(TEXT("un circuit en surcharge"), Summary.OverloadedCircuits, 1);
	TestEqual(TEXT("puissance cumulee"), static_cast<float>(Summary.Watts), 7475.0f, 1e-1f);

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Power.Commands — circuits, affectation, undo, refus, persistance.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPowerCommandsTest, "Sceno.Power.Commands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoPowerCommandsTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakePowerTestDirectory();
	const FString DatabasePath = Directory / TEXT("power.db");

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
	FScenoPowerRepo Power(Database);

	FScenoProject Project;
	Project.Name = TEXT("Projet energie");
	FScenoLayer Layer;
	Layer.Name = TEXT("Scene");
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.power");
	Type.Name = TEXT("Pupitre 575 W");
	Type.Footprint = 12;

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

	auto AddFixture = [&](const FVector& Location) -> FScenoFixture
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = Project.Id;
		Fixture.LayerId = Layer.Id;
		Fixture.TypeId = Type.Id;
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1;
		Fixture.Address = 1;
		Fixture.Location = Location;
		Fixtures.Insert(Fixture);
		return Fixture;
	};

	const FScenoFixture A = AddFixture(FVector(0.0, 0.0, 0.0));
	const FScenoFixture B = AddFixture(FVector(500.0, 0.0, 0.0));
	TestTrue(TEXT("deux fixtures"), !A.Id.IsEmpty() && !B.Id.IsEmpty());

	// --- puissance declaree par type ---------------------------------------
	TestTrue(TEXT("puissance ecrite"), Power.SetTypePower(Type.Id, 575.0));
	double Watts = 0.0;
	TestTrue(TEXT("puissance relue"), Power.GetTypePower(Type.Id, Watts));
	TestEqual(TEXT("575 W"), static_cast<float>(Watts), 575.0f, 1e-3f);
	TestFalse(TEXT("type absent"), Power.GetTypePower(TEXT("type.inconnu"), Watts));
	TestEqual(TEXT("puissance 0 pour un type absent"), static_cast<float>(Watts), 0.0f, 1e-6f);

	FScenoChangeBus Bus;
	FScenoUndoStack Undo(Database, Bus);
	FScenoPowerCommands Commands(Database, Bus);
	Commands.SetUndoStack(&Undo);

	// --- creation et validations -------------------------------------------
	FScenoCircuit Circuit = MakeCircuit();
	Circuit.ProjectId = Project.Id;
	TestEqual(TEXT("circuit cree"), Commands.CreateCircuit(Circuit, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TArray<FScenoCircuit> Stored;
	TestEqual(TEXT("ListByProject"), Power.ListByProject(Project.Id, Stored), 1);

	FScenoCircuit BadPhase = MakeCircuit();
	BadPhase.ProjectId = Project.Id;
	BadPhase.Phase = TEXT("L4");
	TestEqual(TEXT("phase inconnue refusee"),
		Commands.CreateCircuit(BadPhase, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	FScenoCircuit BadBreaker = MakeCircuit();
	BadBreaker.ProjectId = Project.Id;
	BadBreaker.BreakerAmps = 0.0;
	TestEqual(TEXT("disjoncteur nul refuse"),
		Commands.CreateCircuit(BadBreaker, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	FScenoCircuit BadCos = MakeCircuit();
	BadCos.ProjectId = Project.Id;
	BadCos.CosPhi = 1.2;
	TestEqual(TEXT("cos phi > 1 refuse"),
		Commands.CreateCircuit(BadCos, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	// --- affectation --------------------------------------------------------
	const int32 UndoBefore = Undo.NumUndo();
	TestEqual(TEXT("fixture A affectee"),
		Commands.AssignFixture(A.Id, Circuit.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("fixture B affectee"),
		Commands.AssignFixture(B.Id, Circuit.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("une affectation = une entree"), Undo.NumUndo(), UndoBefore + 2);
	TestEqual(TEXT("deux fixtures sur le circuit"), Power.CountFixtureUses(Circuit.Id), 2);

	FScenoFixture Reloaded;
	TestTrue(TEXT("relecture A"), Fixtures.GetById(A.Id, Reloaded));
	TestEqual(TEXT("circuit persisté sur la fixture"), Reloaded.CircuitId, Circuit.Id);

	TestEqual(TEXT("circuit encore charge : suppression refusee"),
		Commands.DeleteCircuit(Circuit.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);
	TestEqual(TEXT("circuit toujours la"), Power.ListByProject(Project.Id, Stored), 1);

	if (TestTrue(TEXT("undo de l'affectation B"), Undo.Undo(Error)))
	{
		TestEqual(TEXT("une fixture apres undo"), Power.CountFixtureUses(Circuit.Id), 1);
	}
	if (TestTrue(TEXT("redo de l'affectation B"), Undo.Redo(Error)))
	{
		TestEqual(TEXT("deux fixtures apres redo"), Power.CountFixtureUses(Circuit.Id), 2);
	}

	// --- mise a jour du circuit puis undo ----------------------------------
	TestEqual(TEXT("disjoncteur change"),
		Commands.SetBreaker(Circuit.Id, 32.0, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	FScenoCircuit CircuitReload;
	TestTrue(TEXT("circuit relu"), Power.GetById(Circuit.Id, CircuitReload));
	TestEqual(TEXT("32 A"), static_cast<float>(CircuitReload.BreakerAmps), 32.0f, 1e-4f);
	TestTrue(TEXT("undo du disjoncteur"), Undo.Undo(Error));
	TestTrue(TEXT("relecture apres undo"), Power.GetById(Circuit.Id, CircuitReload));
	TestEqual(TEXT("16 A restaure"), static_cast<float>(CircuitReload.BreakerAmps), 16.0f, 1e-4f);

	TestEqual(TEXT("disjoncteur hors bornes refuse"),
		Commands.SetBreaker(Circuit.Id, 500.0, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);
	TestEqual(TEXT("phase changee"),
		Commands.SetPhase(Circuit.Id, TEXT("L2"), EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("cos phi change"),
		Commands.SetCosPhi(Circuit.Id, 1.0, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);

	// --- detachement puis suppression --------------------------------------
	TestEqual(TEXT("detachement A"),
		Commands.ClearFixture(A.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestTrue(TEXT("undo du detachement"), Undo.Undo(Error));
	TestEqual(TEXT("A revenue sur le circuit"), Power.CountFixtureUses(Circuit.Id), 2);

	TestEqual(TEXT("detachement A"), Commands.ClearFixture(A.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("detachement B"), Commands.ClearFixture(B.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("circuit libre"), Power.CountFixtureUses(Circuit.Id), 0);

	TestEqual(TEXT("suppression acceptee"),
		Commands.DeleteCircuit(Circuit.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("plus de circuit"), Power.ListByProject(Project.Id, Stored), 0);
	if (TestTrue(TEXT("undo de la suppression"), Undo.Undo(Error)))
	{
		FScenoCircuit Restored;
		if (TestTrue(TEXT("circuit restaure"), Power.GetById(Circuit.Id, Restored)))
		{
			TestEqual(TEXT("nom restaure"), Restored.Name, FString(TEXT("Pupitre 1")));
			TestEqual(TEXT("phase restauree"), Restored.Phase, FString(TEXT("L2")));
		}
	}

	// --- persistance --------------------------------------------------------
	Database.Close();
	if (!TestTrue(TEXT("base rouverte"), Database.Open(DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}
	FScenoPowerRepo Reopened(Database);
	FScenoCircuit Persisted;
	TestTrue(TEXT("circuit persiste"), Reopened.GetById(Circuit.Id, Persisted));
	TestEqual(TEXT("cos phi persiste"), static_cast<float>(Persisted.CosPhi), 1.0f, 1e-4f);

	FScenoFixtureRepo ReopenedFixtures(Database);
	FScenoFixture FixtureReload;
	TestTrue(TEXT("fixture relue"), ReopenedFixtures.GetById(A.Id, FixtureReload));
	TestTrue(TEXT("fixture detachee"), FixtureReload.CircuitId.IsEmpty());
	double TypeWatts = 0.0;
	TestTrue(TEXT("puissance de type relue"), Reopened.GetTypePower(Type.Id, TypeWatts));
	TestEqual(TEXT("575 W persistes"), static_cast<float>(TypeWatts), 575.0f, 1e-3f);

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
