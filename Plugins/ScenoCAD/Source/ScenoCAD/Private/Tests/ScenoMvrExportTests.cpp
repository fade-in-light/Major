// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeBus.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "MVR/ScenoMvrExporter.h"
#include "MVR/ScenoMvrImporter.h"
#include "Misc/Paths.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeExportTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/MvrExport") /
			FString::Printf(TEXT("export-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	bool CreateExportType(FScenoDatabase& Database)
	{
		FScenoFixtureRepo Fixtures(Database);
		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.export.mh1");
		Type.Name = TEXT("Robe Lighting@Robin Esprite");
		Type.Footprint = 16;
		Type.ModesJson = TEXT("[{\"name\":\"Mode 1 - Standard 16 bit\",\"footprint\":16}]");
		return Fixtures.UpsertType(Type);
	}

	bool CreateExportLayer(FScenoLayerRepo& Layers, const FString& ProjectId, const FString& Name)
	{
		FScenoLayer Layer;
		Layer.ProjectId = ProjectId;
		Layer.Name = Name;
		return Layers.Create(Layer) ? true : false;
	}

	bool CreateExportFixture(FScenoFixtureRepo& Fixtures, const FString& ProjectId, const FString& LayerId,
		const FString& TypeId, int32 Universe, int32 Address, const FVector& Location, double Yaw)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = ProjectId;
		Fixture.LayerId = LayerId;
		Fixture.TypeId = TypeId;
		Fixture.DmxMode = TEXT("Mode 1 - Standard 16 bit");
		Fixture.Universe = Universe;
		Fixture.Address = Address;
		Fixture.Location = Location;
		Fixture.Rotation = FRotator(0.0, Yaw, 0.0);
		return Fixtures.Insert(Fixture);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Catalog.MvrExport — aller-retour export puis import : comptes, calques,
// univers/adresses, positions au millimetre, lacets, avertissements.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMvrExportTest, "Sceno.Catalog.MvrExport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoMvrExportTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeExportTestDirectory();
	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("export.db"), Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	if (!TestTrue(TEXT("type cree"), CreateExportType(Database)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoLayerRepo Layers(Database);
	FScenoFixtureRepo Fixtures(Database);

	FScenoProject Source;
	Source.Name = TEXT("Source");
	if (!TestTrue(TEXT("projet source"), Projects.Create(Source)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	if (!TestTrue(TEXT("calque Face"), CreateExportLayer(Layers, Source.Id, TEXT("Face")))
		|| !TestTrue(TEXT("calque Fond"), CreateExportLayer(Layers, Source.Id, TEXT("Fond"))))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	TArray<FScenoLayer> SourceLayers = Layers.ListByProject(Source.Id);
	FString FaceId;
	FString FondId;
	for (const FScenoLayer& Layer : SourceLayers)
	{
		(Layer.Name == TEXT("Face") ? FaceId : FondId) = Layer.Id;
	}

	TestTrue(TEXT("fixture a"), CreateExportFixture(Fixtures, Source.Id, FaceId,
		TEXT("type.export.mh1"), 1, 1, FVector(100.0, 200.0, 300.0), 0.0));
	TestTrue(TEXT("fixture b"), CreateExportFixture(Fixtures, Source.Id, FaceId,
		TEXT("type.export.mh1"), 42, 190, FVector(-500.0, 0.0, 750.0), 90.0));
	TestTrue(TEXT("fixture c"), CreateExportFixture(Fixtures, Source.Id, FondId,
		TEXT("type.export.mh1"), 62, 512, FVector(0.0, -1250.5, 0.0), -45.0));

	// --- export -------------------------------------------------------------
	const FString File = Directory / TEXT("export.mvr");
	FScenoMvrExporter Exporter(Database);
	const FScenoMvrExportResult Exported = Exporter.ExportProject(Source.Id, File);

	if (!TestTrue(TEXT("export reussi"), Exported.bSucceeded))
	{
		AddError(Exported.Error);
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}
	TestEqual(TEXT("3 fixtures exportees"), Exported.Fixtures, 3);
	TestEqual(TEXT("2 calques exportes"), Exported.Layers, 2);
	TestTrue(TEXT("fichier ecrit"), IFileManager::Get().FileExists(*File));

	// --- re-import dans un autre projet ------------------------------------
	FScenoProject Target;
	Target.Name = TEXT("Cible");
	if (!TestTrue(TEXT("projet cible"), Projects.Create(Target)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoChangeBus Bus;
	FScenoMvrImporter Importer(Database, Bus);
	FScenoMvrImportOptions Options;
	Options.ProjectId = Target.Id;

	const FScenoMvrImportResult Imported = Importer.ImportFile(File, Options);
	if (!TestTrue(TEXT("re-import reussi"), Imported.bSucceeded))
	{
		AddError(Imported.Error);
	}
	TestEqual(TEXT("3 fixtures relues"), Imported.FixturesFound, 3);
	TestEqual(TEXT("3 fixtures ecrites"), Imported.Imported, 3);
	TestEqual(TEXT("2 calques recreees"), Imported.CreatedLayers.Num(), 2);
	TestEqual(TEXT("aucun type inconnu"), Imported.UnknownTypes, 0);

	TArray<FScenoFixture> RoundTrip;
	TestEqual(TEXT("3 fixtures en base"), Fixtures.ListByProject(Target.Id, RoundTrip), 3);

	// Univers, adresses et positions : le point de l'aller-retour.
	struct FExpect { int32 Universe; int32 Address; FVector Location; };
	const FExpect Expected[] = {
		{ 1, 1, FVector(100.0, 200.0, 300.0) },
		{ 42, 190, FVector(-500.0, 0.0, 750.0) },
		{ 62, 512, FVector(0.0, -1250.5, 0.0) },
	};

	for (const FExpect& Entry : Expected)
	{
		const FScenoFixture* Found = RoundTrip.FindByPredicate([&Entry](const FScenoFixture& F)
		{
			return F.Universe == Entry.Universe && F.Address == Entry.Address;
		});
		if (!TestNotNull(*FString::Printf(TEXT("fixture U%d A%d revenue"), Entry.Universe, Entry.Address), Found))
		{
			continue;
		}
		TestEqual(*FString::Printf(TEXT("X U%d A%d"), Entry.Universe, Entry.Address),
			static_cast<float>(Found->Location.X), static_cast<float>(Entry.Location.X), 0.1f);
		TestEqual(*FString::Printf(TEXT("Y U%d A%d"), Entry.Universe, Entry.Address),
			static_cast<float>(Found->Location.Y), static_cast<float>(Entry.Location.Y), 0.1f);
		TestEqual(*FString::Printf(TEXT("Z U%d A%d"), Entry.Universe, Entry.Address),
			static_cast<float>(Found->Location.Z), static_cast<float>(Entry.Location.Z), 0.1f);
	}

	// Lacets : 90 et -45 doivent revenir tels quels (le miroir Y est compense par le parseur).
	const FScenoFixture* Turned = RoundTrip.FindByPredicate([](const FScenoFixture& F)
	{
		return F.Universe == 42 && F.Address == 190;
	});
	if (Turned != nullptr)
	{
		TestEqual(TEXT("lacet 90"), static_cast<float>(Turned->Rotation.Yaw), 90.0f, 0.5f);
	}
	const FScenoFixture* Tilted = RoundTrip.FindByPredicate([](const FScenoFixture& F)
	{
		return F.Universe == 62 && F.Address == 512;
	});
	if (Tilted != nullptr)
	{
		TestEqual(TEXT("lacet -45"), static_cast<float>(Tilted->Rotation.Yaw), -45.0f, 0.5f);
	}

	// Types GDTF : les trois fixtures connues retrouvent leur type par le nom de fiche.
	const FScenoFixture* Known = RoundTrip.FindByPredicate([](const FScenoFixture& F)
	{
		return F.Universe == 1 && F.Address == 1;
	});
	if (Known != nullptr)
	{
		TestEqual(TEXT("type retrouve par GDTFSpec"), Known->TypeId, FString(TEXT("type.export.mh1")));
		TestEqual(TEXT("mode conserve"), Known->DmxMode, FString(TEXT("Mode 1 - Standard 16 bit")));
	}

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
