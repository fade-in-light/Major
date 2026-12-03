// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "Export/ScenoSceneJson.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoPowerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeExportTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Export") /
			FString::Printf(TEXT("export-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Export.Json — snapshot, contrat versionne et relecture fidele.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoExportJsonTest, "Sceno.Export.Json",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoExportJsonTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeExportTestDirectory();
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("export.db"), Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Export \"scene\"");
	TestTrue(TEXT("projet cree"), Projects.Create(Project));

	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	Layer.ProjectId = Project.Id;
	Layer.Name = TEXT("Parc");
	Layer.Color = TEXT("#c04020");
	Layer.bLocked = true;
	TestTrue(TEXT("calque cree"), Layers.Create(Layer));

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.export");
	Type.Name = TEXT("Wash export");
	Type.Manufacturer = TEXT("Sceno");
	Type.Category = TEXT("Wash");
	Type.Footprint = 16;
	Type.WidthCm = 32.0;
	Type.HeightCm = 41.0;
	Type.DepthCm = 24.0;
	Type.WeightKg = 8.5;
	Type.PowerWatts = 250.0;
	TestTrue(TEXT("type cree"), Fixtures.UpsertType(Type));

	FScenoPowerRepo Power(Database);
	FScenoCircuit Circuit;
	Circuit.ProjectId = Project.Id;
	Circuit.Name = TEXT("Pupitre");
	Circuit.Phase = TEXT("L2");
	Circuit.Voltage = 230.0;
	Circuit.BreakerAmps = 16.0;
	Circuit.CosPhi = 0.95;
	TestTrue(TEXT("circuit cree"), Power.Create(Circuit));

	FScenoFixture Fixture;
	Fixture.ProjectId = Project.Id;
	Fixture.LayerId = Layer.Id;
	Fixture.TypeId = Type.Id;
	Fixture.CircuitId = Circuit.Id;
	Fixture.DmxMode = TEXT("Basic");
	Fixture.Universe = 2;
	Fixture.Address = 33;
	Fixture.Location = FVector(125.0, -75.0, 450.0);
	Fixture.Rotation = FRotator(0.0, 90.0, 0.0);
	Fixture.MetaJson = TEXT("{\"color\":\"#ff0000\"}");
	TestTrue(TEXT("fixture creee"), Fixtures.Insert(Fixture));

	FScenoCableRepo Cables(Database);
	FScenoCable Cable;
	Cable.ProjectId = Project.Id;
	Cable.FromFixture = Fixture.Id;
	Cable.ToFixture = Fixture.Id;
	Cable.Connector = TEXT("XLR5");
	Cable.LengthM = 4.5;
	Cable.Notes = TEXT("test");
	// Le repo refuse une auto-liaison : on garde un cable valide entre deux fixtures.
	FScenoFixture Other;
	Other.ProjectId = Project.Id;
	Other.LayerId = Layer.Id;
	Other.TypeId = Type.Id;
	Other.DmxMode = TEXT("Basic");
	Other.Universe = 2;
	Other.Address = 49;
	Other.Location = FVector(500.0, 0.0, 450.0);
	TestTrue(TEXT("seconde fixture"), Fixtures.Insert(Other));
	Cable.ToFixture = Other.Id;
	TestTrue(TEXT("cable cree"), Cables.Create(Cable));

	FScenoSceneSnapshot Snapshot;
	TestTrue(TEXT("snapshot construit"),
		ScenoSceneJson::BuildSnapshot(Database, Project.Id, Snapshot, Error));
	TestEqual(TEXT("snapshot : deux fixtures"), Snapshot.Fixtures.Num(), 2);
	TestEqual(TEXT("snapshot : un cable"), Snapshot.Cables.Num(), 1);
	TestEqual(TEXT("snapshot : un circuit"), Snapshot.Circuits.Num(), 1);

	FString Json;
	TestTrue(TEXT("json construit"), ScenoSceneJson::ToJson(Snapshot, Json, Error));
	TestTrue(TEXT("format declare"), Json.Contains(TEXT("\"format\": \"sceno.scene\"")));
	TestTrue(TEXT("version declaree"), Json.Contains(TEXT("\"version\": 1")));
	TestTrue(TEXT("nom echappe"), Json.Contains(TEXT("Export \\\"scene\\\"")));

	FScenoSceneSnapshot ReadBack;
	TestTrue(TEXT("json relu"), ScenoSceneJson::FromJson(Json, ReadBack, Error));
	TestEqual(TEXT("projet relu"), ReadBack.Project.Id, Project.Id);
	TestEqual(TEXT("calque relu"), ReadBack.Layers.Num(), 1);
	TestTrue(TEXT("calque verrouille"), ReadBack.Layers[0].bLocked);
	TestEqual(TEXT("type relu"), ReadBack.Types.Num(), 1);
	TestEqual(TEXT("largeur relue"), static_cast<float>(ReadBack.Types[0].WidthCm), 32.0f, 1e-3f);
	TestEqual(TEXT("puissance relue"), static_cast<float>(ReadBack.Types[0].PowerWatts), 250.0f, 1e-3f);
	TestEqual(TEXT("fixture relue"), ReadBack.Fixtures.Num(), 2);
	if (ReadBack.Fixtures.Num() == 2)
	{
		TestEqual(TEXT("patch relu"), ReadBack.Fixtures[0].Address, 33);
		TestEqual(TEXT("univers relu"), ReadBack.Fixtures[0].Universe, 2);
		TestEqual(TEXT("x relu"), static_cast<float>(ReadBack.Fixtures[0].Location.X), 125.0f, 1e-3f);
		TestEqual(TEXT("yaw relu"), static_cast<float>(ReadBack.Fixtures[0].Rotation.Yaw), 90.0f, 1e-3f);
		TestEqual(TEXT("circuit relu"), ReadBack.Fixtures[0].CircuitId, Circuit.Id);
		TestEqual(TEXT("meta relu"), ReadBack.Fixtures[0].MetaJson,
			FString(TEXT("{\"color\":\"#ff0000\"}")));
	}
	TestEqual(TEXT("cable relu"), ReadBack.Cables.Num(), 1);
	if (ReadBack.Cables.Num() == 1)
	{
		TestEqual(TEXT("connecteur relu"), ReadBack.Cables[0].Connector, FString(TEXT("XLR5")));
		TestEqual(TEXT("longueur relue"), static_cast<float>(ReadBack.Cables[0].LengthM), 4.5f, 1e-3f);
	}

	const FString Path = Directory / TEXT("scene.json");
	TestTrue(TEXT("fichier ecrit"), ScenoSceneJson::WriteFile(Database, Project.Id, Path, Error));
	TestTrue(TEXT("fichier present"), IFileManager::Get().FileExists(*Path));
	FScenoSceneSnapshot FromDisk;
	TestTrue(TEXT("fichier relu"), ScenoSceneJson::ReadFile(Path, FromDisk, Error));
	TestEqual(TEXT("fixtures du disque"), FromDisk.Fixtures.Num(), 2);

	TArray<uint8> Bytes;
	FFileHelper::LoadFileToArray(Bytes, *Path);
	TestTrue(TEXT("JSON UTF-8 sans BOM"), Bytes.Num() > 0 && Bytes[0] == '{');

	FScenoSceneSnapshot Rejected;
	TestFalse(TEXT("version inconnue refusee"),
		ScenoSceneJson::FromJson(TEXT("{\"format\":\"sceno.scene\",\"version\":99}"), Rejected, Error));
	TestTrue(TEXT("raison version"), Error.Contains(TEXT("version")));
	TestFalse(TEXT("json invalide refuse"),
		ScenoSceneJson::FromJson(TEXT("{"), Rejected, Error));

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
