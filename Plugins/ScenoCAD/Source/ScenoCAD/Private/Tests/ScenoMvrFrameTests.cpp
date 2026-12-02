// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "MVR/MvrParser.h"
#include "MVR/MvrWriter.h"
#include "MVR/ScenoMvrExporter.h"
#include "Misc/Paths.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeFrameTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/MvrFrame") /
			FString::Printf(TEXT("frame-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Catalog.MvrFrame — repere exporte, sur des coordonnees fixees a la main.
//
// Un aller-retour export->import prouve seulement que les deux cotes s'accordent : un miroir
// applique des deux cotes le passe. Ce test lit donc le XML produit et compare a des valeurs
// ecrites ici, independantes du code de conversion.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMvrFrameTest, "Sceno.Catalog.MvrFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoMvrFrameTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeFrameTestDirectory();
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("frame.db"), Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoFixtureRepo Fixtures(Database);
	FScenoLayerRepo Layers(Database);

	FScenoProject Project;
	Project.Name = TEXT("Repere");
	FScenoLayer Layer;
	Layer.Name = TEXT("Pose");
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.frame");
	Type.Name = TEXT("Fixture Repere");
	Type.Footprint = 1;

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

	// Fixture de reference : 100, 200, 300 cm et lacet 90, univers 42 adresse 190.
	FScenoFixture Fixture;
	Fixture.ProjectId = Project.Id;
	Fixture.LayerId = Layer.Id;
	Fixture.TypeId = Type.Id;
	Fixture.DmxMode = TEXT("Basic");
	Fixture.Universe = 42;
	Fixture.Address = 190;
	Fixture.Location = FVector(100.0, 200.0, 300.0);
	Fixture.Rotation = FRotator(0.0, 90.0, 0.0);
	if (!TestTrue(TEXT("fixture"), Fixtures.Insert(Fixture)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	// --- la scene MVR porte le repere du modele ----------------------------
	FScenoMvrExporter Exporter(Database);
	TArray<FString> Warnings;
	const FScenoMvrScene Scene = Exporter.BuildScene(Project.Id, Warnings);
	if (!TestEqual(TEXT("un calque, une fixture"), Scene.Layers.Num(), 1)
		|| !TestEqual(TEXT("une fixture"), Scene.Layers[0].Fixtures.Num(), 1))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	const FScenoFixtureInstance& Instance = Scene.Layers[0].Fixtures[0];
	// 100 cm -> 1 m ; Y garde son signe (200 cm -> 2 m).
	TestEqual(TEXT("scene X (m)"), static_cast<float>(Instance.Transform.GetLocation().X), 1.0f, 1e-4f);
	TestEqual(TEXT("scene Y (m)"), static_cast<float>(Instance.Transform.GetLocation().Y), 2.0f, 1e-4f);
	TestEqual(TEXT("scene Z (m)"), static_cast<float>(Instance.Transform.GetLocation().Z), 3.0f, 1e-4f);
	TestEqual(TEXT("scene lacet"), static_cast<float>(Instance.Transform.Rotator().Yaw), 90.0f, 1e-3f);
	TestEqual(TEXT("spec GDTF"), Instance.GdtfSpec, FString(TEXT("Fixture Repere")));

	// --- XML : valeurs attendues, ecrites a la main -------------------------
	const FString Xml = FMvrWriter::WriteToString(Scene);


	// (42-1)*512 + 190 = 21182 : adresse DMX absolue.
	TestTrue(TEXT("adresse absolue 42/190"),
		Xml.Contains(TEXT("<Address break=\"0\">21182</Address>")));
	TestTrue(TEXT("spec en element"),
		Xml.Contains(TEXT("<GDTFSpec>Fixture Repere.gdtf</GDTFSpec>")));
	TestTrue(TEXT("version MVR declaree"),
		Xml.Contains(TEXT("verMajor=\"1\" verMinor=\"5\"")));

	// Le lacet n'est pas inverse : axe X local tourne de 90 degres -> (0, 1, 0).
	TestTrue(TEXT("axe X local a 90 degres"),
		Xml.Contains(TEXT("{0.000000,1.000000,0.000000}")));

	// --- relecture par le parseur, valeurs fixes ---------------------------
	FScenoMvrScene Reparsed;
	if (TestTrue(TEXT("XML relu"), FMvrParser::ParseString(Xml, Reparsed, Error)))
	{
		if (TestEqual(TEXT("une fixture relue"), Reparsed.Layers.Num(), 1)
			&& TestEqual(TEXT("une instance"), Reparsed.Layers[0].Fixtures.Num(), 1))
		{
			const FScenoFixtureInstance& Back = Reparsed.Layers[0].Fixtures[0];
			TestEqual(TEXT("relu X (m)"), static_cast<float>(Back.Transform.GetLocation().X), 1.0f, 1e-3f);
			TestEqual(TEXT("relu Y (m)"), static_cast<float>(Back.Transform.GetLocation().Y), 2.0f, 1e-3f);
			TestEqual(TEXT("relu Z (m)"), static_cast<float>(Back.Transform.GetLocation().Z), 3.0f, 1e-3f);
			TestEqual(TEXT("relu lacet"), static_cast<float>(Back.Transform.Rotator().Yaw), 90.0f, 0.1f);
			TestEqual(TEXT("relu univers"), Back.Universe, 42);
			TestEqual(TEXT("relu adresse"), Back.Address, 190);
			TestEqual(TEXT("relu spec"), Back.GdtfSpec, FString(TEXT("Fixture Repere.gdtf")));
		}
	}

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
