// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoPowerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Validation/ScenoValidation.h"

namespace
{
	FScenoValidationFixture MakeFixture(const TCHAR* Id, double X, double Y,
		int32 Universe, int32 Address, int32 Footprint)
	{
		FScenoValidationFixture Fixture;
		Fixture.Id = Id;
		Fixture.Label = Id;
		Fixture.Location = FVector(X, Y, 0.0);
		Fixture.Universe = Universe;
		Fixture.Address = Address;
		Fixture.Footprint = Footprint;
		Fixture.WidthCm = 100.0;
		Fixture.DepthCm = 60.0;
		return Fixture;
	}

	FScenoValidationCircuit MakeCircuit(const TCHAR* Id)
	{
		FScenoValidationCircuit Circuit;
		Circuit.Id = Id;
		Circuit.Name = Id;
		Circuit.Phase = TEXT("L1");
		Circuit.Voltage = 230.0;
		Circuit.BreakerAmps = 16.0;
		Circuit.CosPhi = 0.95;
		return Circuit;
	}

	TArray<FScenoValidationIssue> RunOnly(const FScenoValidationScene& Scene, const FString& RuleId)
	{
		const TArray<TSharedRef<IScenoValidationRule>> Rules = FScenoValidationEngine::DefaultRules();
		TSet<FString> Disabled;
		for (const FScenoValidationRuleInfo& Info : FScenoValidationEngine::DescribeRules(Rules))
		{
			if (Info.Id != RuleId)
			{
				Disabled.Add(Info.Id);
			}
		}
		return FScenoValidationEngine::Run(Scene, Rules, Disabled);
	}

	FString MakeValidationTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Validation") /
			FString::Printf(TEXT("validation-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Validation.Rules — chaque regle est independante et non destructive.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoValidationRulesTest, "Sceno.Validation.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoValidationRulesTest::RunTest(const FString& Parameters)
{
	// --- DMX : chevauchement de deux blocs de 16 canaux ---------------------
	{
		FScenoValidationScene Scene;
		Scene.Fixtures.Add(MakeFixture(TEXT("a"), 0.0, 0.0, 1, 1, 16));
		Scene.Fixtures.Add(MakeFixture(TEXT("b"), 500.0, 0.0, 1, 8, 16));
		const TArray<FScenoValidationIssue> Issues = RunOnly(Scene, ScenoValidationRuleIds::DmxOverlap);
		TestEqual(TEXT("un chevauchement DMX"), Issues.Num(), 1);
		if (Issues.Num() == 1)
		{
			TestEqual(TEXT("gravite erreur"), static_cast<int32>(Issues[0].Severity),
				static_cast<int32>(EScenoValidationSeverity::Error));
			TestTrue(TEXT("message comprehensible"), Issues[0].Message.Contains(TEXT("chevauche")));
			TestEqual(TEXT("fixture visee"), Issues[0].SubjectId, FString(TEXT("a")));
		}

		Scene.Fixtures[1].Address = 17;
		TestEqual(TEXT("blocs adjacents sans conflit"),
			RunOnly(Scene, ScenoValidationRuleIds::DmxOverlap).Num(), 0);
	}

	// --- DMX : plage hors bornes -------------------------------------------
	{
		FScenoValidationScene Scene;
		Scene.Fixtures.Add(MakeFixture(TEXT("out"), 0.0, 0.0, 1, 500, 16));
		const TArray<FScenoValidationIssue> Issues = RunOnly(Scene, ScenoValidationRuleIds::DmxRange);
		TestEqual(TEXT("plage invalide signalee"), Issues.Num(), 1);
		if (Issues.Num() == 1)
		{
			TestTrue(TEXT("fin hors 512"), Issues[0].Message.Contains(TEXT("512")));
		}

		Scene.Fixtures[0].Address = 1;
		Scene.Fixtures[0].Universe = 0;
		TestEqual(TEXT("univers invalide signale"),
			RunOnly(Scene, ScenoValidationRuleIds::DmxRange).Num(), 1);
	}

	// --- collision 2D : rectangles orientes ---------------------------------
	{
		FScenoValidationScene Scene;
		Scene.Fixtures.Add(MakeFixture(TEXT("left"), 0.0, 0.0, 1, 1, 16));
		Scene.Fixtures.Add(MakeFixture(TEXT("right"), 90.0, 0.0, 1, 17, 16));
		TestEqual(TEXT("emprises qui se chevauchent"),
			RunOnly(Scene, ScenoValidationRuleIds::LayoutCollision).Num(), 1);

		Scene.Fixtures[1].Location.X = 200.0;
		TestEqual(TEXT("emprises separees"),
			RunOnly(Scene, ScenoValidationRuleIds::LayoutCollision).Num(), 0);

		// A 90 cm, une rotation de 90 deg change l'emprise X de 100 en 60 : plus de collision.
		Scene.Fixtures[1].Location.X = 90.0;
		Scene.Fixtures[1].Rotation.Yaw = 90.0;
		TestEqual(TEXT("rotation prise en compte"),
			RunOnly(Scene, ScenoValidationRuleIds::LayoutCollision).Num(), 0);
	}

	// --- energie : marge, surcharge, puissance inconnue --------------------
	{
		FScenoValidationScene Scene;
		Scene.Circuits.Add(MakeCircuit(TEXT("circuit.a")));
		for (int32 Index = 0; Index < 6; ++Index)
		{
			FScenoValidationFixture Fixture = MakeFixture(*FString::Printf(TEXT("p%d"), Index),
				Index * 200.0, 0.0, 1, 1 + Index * 16, 16);
			Fixture.CircuitId = TEXT("circuit.a");
			Fixture.Watts = 575.0;
			Scene.Fixtures.Add(Fixture);
		}
		const TArray<FScenoValidationIssue> Warning = RunOnly(Scene, ScenoValidationRuleIds::PowerBudget);
		TestEqual(TEXT("avertissement de marge"), Warning.Num(), 1);
		if (Warning.Num() == 1)
		{
			TestEqual(TEXT("gravite avertissement"), static_cast<int32>(Warning[0].Severity),
				static_cast<int32>(EScenoValidationSeverity::Warning));
		}

		Scene.Fixtures.Add(MakeFixture(TEXT("p6"), 2000.0, 0.0, 1, 97, 16));
		Scene.Fixtures.Last().CircuitId = TEXT("circuit.a");
		Scene.Fixtures.Last().Watts = 575.0;
		const TArray<FScenoValidationIssue> Overload = RunOnly(Scene, ScenoValidationRuleIds::PowerBudget);
		TestTrue(TEXT("surcharge detectee"), Overload.ContainsByPredicate(
			[](const FScenoValidationIssue& Issue)
			{
				return Issue.Severity == EScenoValidationSeverity::Error;
			}));

		Scene.Fixtures.Last().Watts = 0.0;
		const TArray<FScenoValidationIssue> Unrated = RunOnly(Scene, ScenoValidationRuleIds::PowerBudget);
		TestTrue(TEXT("puissance inconnue signalee"), Unrated.ContainsByPredicate(
			[](const FScenoValidationIssue& Issue)
			{
				return Issue.Severity == EScenoValidationSeverity::Info
					&& Issue.Message.Contains(TEXT("minorant"));
			}));
	}

	// --- circuit absent -----------------------------------------------------
	{
		FScenoValidationScene Scene;
		FScenoValidationFixture Fixture = MakeFixture(TEXT("orphan"), 0.0, 0.0, 1, 1, 16);
		Fixture.CircuitId = TEXT("circuit.absent");
		Scene.Fixtures.Add(Fixture);
		const TArray<FScenoValidationIssue> Issues =
			RunOnly(Scene, ScenoValidationRuleIds::PowerMissingCircuit);
		TestEqual(TEXT("circuit absent signale"), Issues.Num(), 1);
		if (Issues.Num() == 1)
		{
			TestTrue(TEXT("message circuit"), Issues[0].Message.Contains(TEXT("absent")));
		}
	}

	// --- moteur : desactivation et tri -------------------------------------
	{
		FScenoValidationScene Scene;
		Scene.Fixtures.Add(MakeFixture(TEXT("a"), 0.0, 0.0, 1, 1, 16));
		Scene.Fixtures.Add(MakeFixture(TEXT("b"), 10.0, 0.0, 1, 8, 16));
		TSet<FString> Disabled;
		Disabled.Add(ScenoValidationRuleIds::DmxOverlap);
		Disabled.Add(ScenoValidationRuleIds::LayoutCollision);
		const TArray<FScenoValidationIssue> Issues = FScenoValidationEngine::RunDefault(Scene, Disabled);
		TestEqual(TEXT("regles desactivees ignorees"), Issues.Num(), 0);

		Scene.Fixtures[1].Address = 500;
		const TArray<FScenoValidationIssue> Sorted = FScenoValidationEngine::RunDefault(Scene, Disabled);
		TestTrue(TEXT("issues triees par gravite"),
			Sorted.Num() == 0 || static_cast<int32>(Sorted[0].Severity)
				>= static_cast<int32>(Sorted.Last().Severity));
		TestEqual(TEXT("scene non modifiee"), Scene.Fixtures[1].Address, 500);
	}

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Validation.Loader — instantane SQLite en lecture seule.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoValidationLoaderTest, "Sceno.Validation.Loader",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoValidationLoaderTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeValidationTestDirectory();
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("validation.db"), Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Projet validation");
	if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	Layer.ProjectId = Project.Id;
	Layer.Name = TEXT("Scene");
	TestTrue(TEXT("calque cree"), Layers.Create(Layer));

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.validation");
	Type.Name = TEXT("PAR validation");
	Type.Footprint = 16;
	Type.WidthCm = 120.0;
	Type.DepthCm = 80.0;
	Type.PowerWatts = 575.0;
	TestTrue(TEXT("type cree"), Fixtures.UpsertType(Type));

	FScenoPowerRepo Power(Database);
	FScenoCircuit Circuit;
	Circuit.ProjectId = Project.Id;
	Circuit.Name = TEXT("Pupitre");
	TestTrue(TEXT("circuit cree"), Power.Create(Circuit));

	FScenoFixture Fixture;
	Fixture.ProjectId = Project.Id;
	Fixture.LayerId = Layer.Id;
	Fixture.TypeId = Type.Id;
	Fixture.CircuitId = Circuit.Id;
	Fixture.Universe = 2;
	Fixture.Address = 33;
	Fixture.Location = FVector(100.0, 200.0, 0.0);
	TestTrue(TEXT("fixture creee"), Fixtures.Insert(Fixture));

	FScenoValidationScene Scene;
	if (TestTrue(TEXT("scene chargee"), ScenoValidation::LoadScene(Database, Project.Id, Scene, Error)))
	{
		TestEqual(TEXT("une fixture"), Scene.Fixtures.Num(), 1);
		TestEqual(TEXT("un circuit"), Scene.Circuits.Num(), 1);
		if (Scene.Fixtures.Num() == 1)
		{
			TestEqual(TEXT("label lisible"), Scene.Fixtures[0].Label,
				FString(TEXT("PAR validation U2.033")));
			TestEqual(TEXT("largeur du type"), static_cast<float>(Scene.Fixtures[0].WidthCm),
				120.0f, 1e-3f);
			TestEqual(TEXT("profondeur du type"), static_cast<float>(Scene.Fixtures[0].DepthCm),
				80.0f, 1e-3f);
			TestEqual(TEXT("puissance du type"), static_cast<float>(Scene.Fixtures[0].Watts),
				575.0f, 1e-3f);
			TestEqual(TEXT("footprint du mode"), Scene.Fixtures[0].Footprint, 16);
		}
	}

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
