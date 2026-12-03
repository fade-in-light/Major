// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Calc/ScenoRiggingScene.h"
#include "Calc/TrussSolver.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeRiggingSceneTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoRigging/Tests") /
			FString::Printf(TEXT("scene-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	bool AddFixture(FScenoFixtureRepo& Repo, const FString& ProjectId, const FString& LayerId,
		const FString& TypeId, const FVector& Location)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = ProjectId;
		Fixture.LayerId = LayerId;
		Fixture.TypeId = TypeId;
		Fixture.Location = Location;
		return Repo.Insert(Fixture);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Rigging.Scene — un calque devient un pont, les poids viennent des types.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRiggingSceneTest, "Sceno.Rigging.Scene.Loads",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoRiggingSceneTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeRiggingSceneTestDirectory();
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("scene.db"), Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Scene rigging");
	if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoLayerRepo Layers(Database);
	FScenoLayer Front;
	Front.ProjectId = Project.Id;
	Front.Name = TEXT("Pont avant");
	Front.SortOrder = 1;
	FScenoLayer Back;
	Back.ProjectId = Project.Id;
	Back.Name = TEXT("Pont arriere");
	Back.SortOrder = 2;
	TestTrue(TEXT("calque avant"), Layers.Create(Front));
	TestTrue(TEXT("calque arriere"), Layers.Create(Back));

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixtureTypeRow Moving;
	Moving.Id = TEXT("type.moving");
	Moving.Name = TEXT("Moving head 50");
	Moving.WeightKg = 50.0;
	FScenoFixtureTypeRow Par;
	Par.Id = TEXT("type.par");
	Par.Name = TEXT("PAR 75");
	Par.WeightKg = 75.0;
	FScenoFixtureTypeRow Heavy;
	Heavy.Id = TEXT("type.heavy");
	Heavy.Name = TEXT("Projecteur 100");
	Heavy.WeightKg = 100.0;
	TestTrue(TEXT("type moving"), Fixtures.UpsertType(Moving));
	TestTrue(TEXT("type par"), Fixtures.UpsertType(Par));
	TestTrue(TEXT("type heavy"), Fixtures.UpsertType(Heavy));

	// Pont avant : 8 m, trois charges (50, 50, 75 kg).
	TestTrue(TEXT("fixture A"), AddFixture(Fixtures, Project.Id, Front.Id, Moving.Id, FVector(0.0, 0.0, 600.0)));
	TestTrue(TEXT("fixture B"), AddFixture(Fixtures, Project.Id, Front.Id, Moving.Id, FVector(400.0, 0.0, 600.0)));
	TestTrue(TEXT("fixture C"), AddFixture(Fixtures, Project.Id, Front.Id, Par.Id, FVector(800.0, 0.0, 600.0)));

	// Pont arriere : 6 m sur Y, deux charges de 100 kg.
	TestTrue(TEXT("fixture D"), AddFixture(Fixtures, Project.Id, Back.Id, Heavy.Id, FVector(1000.0, 0.0, 700.0)));
	TestTrue(TEXT("fixture E"), AddFixture(Fixtures, Project.Id, Back.Id, Heavy.Id, FVector(1000.0, 600.0, 700.0)));

	FScenoRiggingSceneSettings Settings;
	Settings.Section = ScenoRiggingScene::MakeExampleSection();
	// 1000 kg par palan : les reactions tournent autour de 120-160 kg, soit environ 6,5:1.
	Settings.HoistCapacityKg = 1000.0;

	FScenoStructure Structure;
	TArray<FString> Warnings;
	if (!TestTrue(TEXT("structure construite"), ScenoRiggingScene::BuildFromProject(Database, Project.Id,
		Settings, Structure, Warnings, Error)))
	{
		AddError(Error);
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	TestEqual(TEXT("deux ponts"), Structure.Spans.Num(), 2);
	TestEqual(TEXT("quatre palans"), Structure.Hoists.Num(), 4);
	TestEqual(TEXT("une section"), Structure.Sections.Num(), 1);
	TestEqual(TEXT("aucun avertissement de projection"), Warnings.Num(), 0);

	const FScenoTrussSpan* FrontSpan = Structure.Spans.FindByPredicate(
		[](const FScenoTrussSpan& Span) { return FMath::IsNearlyEqual(Span.LengthM, 8.0, 1e-6); });
	if (TestNotNull(TEXT("premier pont present"), FrontSpan))
	{
		TestEqual(TEXT("portee du premier pont"), static_cast<float>(FrontSpan->LengthM), 8.0f, 1e-4f);
		TestEqual(TEXT("trois charges"), FrontSpan->Loads.Num(), 3);
		TestEqual(TEXT("charge totale du premier pont"), static_cast<float>(FrontSpan->TotalPointLoadKg()), 175.0f, 1e-4f);
		TestEqual(TEXT("premiere charge a 0 m"), static_cast<float>(FrontSpan->Loads[0].PositionM), 0.0f, 1e-4f);
		TestEqual(TEXT("deuxieme charge a 4 m"), static_cast<float>(FrontSpan->Loads[1].PositionM), 4.0f, 1e-4f);
		TestEqual(TEXT("troisieme charge a 8 m"), static_cast<float>(FrontSpan->Loads[2].PositionM), 8.0f, 1e-4f);
		TestEqual(TEXT("masse de la charge 3"), static_cast<float>(FrontSpan->Loads[2].MassKg), 75.0f, 1e-4f);
		TestEqual(TEXT("poids propre repris"), static_cast<float>(FrontSpan->SelfWeightKgPerM), 8.5f, 1e-4f);
	}

	const FScenoHoistPoint* HoistA = Structure.FindHoist(Structure.Spans[0].HoistAId);
	const FScenoHoistPoint* HoistB = Structure.FindHoist(Structure.Spans[0].HoistBId);
	if (TestNotNull(TEXT("palan A present"), HoistA) && TestNotNull(TEXT("palan B present"), HoistB))
	{
		TestTrue(TEXT("palan A a l'origine"), HoistA->Position.Equals(FVector(0.0, 0.0, 600.0)));
		TestTrue(TEXT("palan B a l'autre bout"), HoistB->Position.Equals(FVector(800.0, 0.0, 600.0)));
		TestEqual(TEXT("capacite des palans"), static_cast<float>(HoistA->CapacityKg), 1000.0f, 1e-4f);
	}

	FScenoStructureResult Result;
	if (!TestTrue(TEXT("structure calculee"), ScenoTrussSolver::Solve(Structure, Result, Error)))
	{
		AddError(Error);
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}
	TestEqual(TEXT("deux resultats de pont"), Result.Spans.Num(), 2);
	TestEqual(TEXT("quatre resultats de palan"), Result.Hoists.Num(), 4);
	TestTrue(TEXT("charge totale inclut le poids propre"), Result.TotalLoadKg > 375.0);
	TestTrue(TEXT("aucune alerte rouge avec 1000 kg"), !Result.HasCriticalAlerts());

	// Capacite volontairement trop faible : les alertes de surcharge doivent etre produites.
	FScenoRiggingSceneSettings OverloadSettings = Settings;
	OverloadSettings.HoistCapacityKg = 50.0;
	FScenoStructure Overloaded;
	TArray<FString> OverloadWarnings;
	FString OverloadError;
	if (TestTrue(TEXT("structure surchargee construite"), ScenoRiggingScene::BuildFromProject(
		Database, Project.Id, OverloadSettings, Overloaded, OverloadWarnings, OverloadError)))
	{
		FScenoStructureResult OverloadResult;
		if (TestTrue(TEXT("structure surchargee calculee"),
			ScenoTrussSolver::Solve(Overloaded, OverloadResult, OverloadError)))
		{
			TestTrue(TEXT("alerte de surcharge"), OverloadResult.Alerts.ContainsByPredicate(
				[](const FScenoRiggingAlert& Alert) { return Alert.Code == TEXT("HOIST_OVERLOAD"); }));
			TestTrue(TEXT("au moins une alerte rouge"), OverloadResult.HasCriticalAlerts());
		}
	}

	// Un poids absent doit refuser le calcul, jamais produire une charge nulle.
	FScenoFixtureTypeRow UnknownWeight = Moving;
	UnknownWeight.WeightKg = 0.0;
	TestTrue(TEXT("poids retire"), Fixtures.UpsertType(UnknownWeight));
	FScenoStructure Refused;
	TArray<FString> RefusedWarnings;
	FString RefusedError;
	TestFalse(TEXT("poids inconnu refuse"), ScenoRiggingScene::BuildFromProject(Database, Project.Id,
		Settings, Refused, RefusedWarnings, RefusedError));
	TestTrue(TEXT("message de poids inconnu"), RefusedError.Contains(TEXT("poids")));

	AddInfo(FString::Printf(TEXT("Scene rigging : %d pont(s), %d palan(s), charge %s kg, utilisation max %s %%"),
		Result.Spans.Num(), Result.Hoists.Num(), *FString::SanitizeFloat(Result.TotalLoadKg, 1),
		*FString::SanitizeFloat(Result.MaxUtilization * 100.0, 0)));

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
