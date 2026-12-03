// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeBus.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Scene/ScenoCableCommands.h"
#include "Scene/ScenoCableLabels.h"

namespace
{
	FString MakeLabelTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/CableLabels") /
			FString::Printf(TEXT("labels-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Cabling.Labels — format `<PREFIXE>-<NNN>`, numero jamais reutilise,
// attribution a la creation, persistance et preservation d'un libelle existant.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCableLabelsTest, "Sceno.Cabling.Labels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoCableLabelsTest::RunTest(const FString& Parameters)
{
	// --- prefixe ------------------------------------------------------------
	TestEqual(TEXT("Cour -> COU"), ScenoCableLabels::MakePrefix(TEXT("Cour")), FString(TEXT("COU")));
	TestEqual(TEXT("espaces et chiffres ignores pour la longueur"),
		ScenoCableLabels::MakePrefix(TEXT("  jardin 2 ")), FString(TEXT("JAR")));
	TestEqual(TEXT("trois caracteres au plus"),
		ScenoCableLabels::MakePrefix(TEXT("Courbe")), FString(TEXT("COU")));
	TestEqual(TEXT("nom vide -> prefixe par defaut"),
		ScenoCableLabels::MakePrefix(TEXT("   ")), FString(TEXT("CAB")));
	TestEqual(TEXT("tirets ignores, casing remonte"),
		ScenoCableLabels::MakePrefix(TEXT("dmx-b")), FString(TEXT("DMX")));

	// --- format -------------------------------------------------------------
	TestEqual(TEXT("trois chiffres"), ScenoCableLabels::FormatLabel(TEXT("COU"), 7),
		FString(TEXT("COU-007")));
	TestEqual(TEXT("au-dela de 999 le numero garde ses chiffres"),
		ScenoCableLabels::FormatLabel(TEXT("COU"), 1234), FString(TEXT("COU-1234")));
	TestEqual(TEXT("prefixe vide -> CAB"), ScenoCableLabels::FormatLabel(TEXT(""), 2),
		FString(TEXT("CAB-002")));
	TestEqual(TEXT("prefixe en minuscules remonte"),
		ScenoCableLabels::FormatLabel(TEXT("cou"), 1), FString(TEXT("COU-001")));

	// --- lecture d'un libelle ----------------------------------------------
	TestEqual(TEXT("numero lu"), ScenoCableLabels::ParseNumber(TEXT("COU-012"), TEXT("COU")), 12);
	TestEqual(TEXT("casse ignoree a la lecture"),
		ScenoCableLabels::ParseNumber(TEXT("cou-012"), TEXT("COU")), 12);
	TestEqual(TEXT("autre prefixe ignore"),
		ScenoCableLabels::ParseNumber(TEXT("JAR-012"), TEXT("COU")), 0);
	TestEqual(TEXT("numero non numerique refuse"),
		ScenoCableLabels::ParseNumber(TEXT("COU-01a"), TEXT("COU")), 0);
	TestEqual(TEXT("sans tiret refuse"), ScenoCableLabels::ParseNumber(TEXT("COU012"), TEXT("COU")), 0);
	TestEqual(TEXT("libelle vide refuse"), ScenoCableLabels::ParseNumber(TEXT(""), TEXT("COU")), 0);

	// --- numero suivant : jamais de reemploi --------------------------------
	TArray<FString> Empty;
	TestEqual(TEXT("premier numero"), ScenoCableLabels::NextNumber(Empty, TEXT("COU")), 1);

	TArray<FString> Mixed;
	Mixed.Add(TEXT("COU-001"));
	Mixed.Add(TEXT("COU-007"));
	Mixed.Add(TEXT("COU-01a"));
	Mixed.Add(TEXT("JAR-090"));
	Mixed.Add(TEXT(""));
	TestEqual(TEXT("max existant + 1"), ScenoCableLabels::NextNumber(Mixed, TEXT("COU")), 8);

	TArray<FString> OtherOnly;
	OtherOnly.Add(TEXT("JAR-090"));
	TestEqual(TEXT("un autre prefixe n'avance pas le compteur"),
		ScenoCableLabels::NextNumber(OtherOnly, TEXT("COU")), 1);

	TArray<FString> Taken;
	Taken.Add(TEXT("COU-002"));
	Taken.Add(TEXT("COU-005"));
	TestEqual(TEXT("libelle suivant"), ScenoCableLabels::NextLabel(Taken, TEXT("Cour")),
		FString(TEXT("COU-006")));

	// --- attribution en memoire --------------------------------------------
	FScenoCable Existing;
	Existing.Label = TEXT("COU-004");
	TArray<FScenoCable> ProjectCables;
	ProjectCables.Add(Existing);

	FScenoCable Fresh;
	TestTrue(TEXT("libelle attribue"), ScenoCableLabels::AssignLabel(Fresh, ProjectCables, TEXT("Cour")));
	TestEqual(TEXT("suite du compteur"), Fresh.Label, FString(TEXT("COU-005")));

	FScenoCable AlreadyLabelled;
	AlreadyLabelled.Label = TEXT("SPEC-42");
	TestFalse(TEXT("un libelle existant n'est pas ecrase"),
		ScenoCableLabels::AssignLabel(AlreadyLabelled, ProjectCables, TEXT("Cour")));
	TestEqual(TEXT("libelle conserve"), AlreadyLabelled.Label, FString(TEXT("SPEC-42")));

	// --- persistance et attribution a la creation --------------------------
	const FString Directory = MakeLabelTestDirectory();
	const FString DatabasePath = Directory / TEXT("labels.db");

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

	FScenoProject Project;
	Project.Name = TEXT("Projet etiquettes");
	FScenoLayer Cour;
	Cour.Name = TEXT("Cour");
	FScenoLayer Jardin;
	Jardin.Name = TEXT("Jardin");
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.labels");
	Type.Name = TEXT("Fixture etiquettes");
	Type.Footprint = 16;

	const bool bSetup = TestTrue(TEXT("projet"), Projects.Create(Project))
		&& TestTrue(TEXT("type"), Fixtures.UpsertType(Type));
	Cour.ProjectId = Project.Id;
	Jardin.ProjectId = Project.Id;
	Jardin.SortOrder = 1;
	const bool bLayers = bSetup && TestTrue(TEXT("calque Cour"), Layers.Create(Cour))
		&& TestTrue(TEXT("calque Jardin"), Layers.Create(Jardin));
	if (!bLayers)
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	auto AddFixture = [&Fixtures, &Project](const FString& LayerId, int32 Address)
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = Project.Id;
		Fixture.LayerId = LayerId;
		Fixture.TypeId = TEXT("type.labels");
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1;
		Fixture.Address = Address;
		Fixture.Location = FVector(Address * 100.0, 0.0, 0.0);
		return Fixtures.Insert(Fixture) ? Fixture : FScenoFixture();
	};

	const FScenoFixture A = AddFixture(Cour.Id, 1);
	const FScenoFixture B = AddFixture(Cour.Id, 33);
	const FScenoFixture C = AddFixture(Cour.Id, 65);
	const FScenoFixture D = AddFixture(Cour.Id, 97);
	const FScenoFixture E = AddFixture(Jardin.Id, 129);
	if (!TestFalse(TEXT("fixtures creees"), A.Id.IsEmpty() || B.Id.IsEmpty() || C.Id.IsEmpty()
		|| D.Id.IsEmpty() || E.Id.IsEmpty()))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoChangeBus Bus;
	FScenoCableCommands Commands(Database, Bus);
	FScenoCableRepo Cables(Database);

	auto AddCable = [&Commands, &Project](const FScenoFixture& From, const FScenoFixture& To,
		const FString& Label, FScenoCable& OutCable)
	{
		OutCable = FScenoCable();
		OutCable.ProjectId = Project.Id;
		OutCable.FromFixture = From.Id;
		OutCable.ToFixture = To.Id;
		OutCable.Connector = TEXT("XLR5");
		OutCable.Label = Label;
		FString CableError;
		return Commands.CreateCable(OutCable, EScenoChangeOrigin::Viewport3D, CableError);
	};

	FScenoCable First;
	TestEqual(TEXT("premier cable cree"), static_cast<int32>(AddCable(A, B, FString(), First)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	TestEqual(TEXT("premier libelle"), First.Label, FString(TEXT("COU-001")));

	FScenoCable Second;
	TestEqual(TEXT("second cable cree"), static_cast<int32>(AddCable(B, C, FString(), Second)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	TestEqual(TEXT("second libelle"), Second.Label, FString(TEXT("COU-002")));

	// Le premier cable disparait : son numero ne doit pas etre redistribue.
	TestTrue(TEXT("cable supprime"), Cables.Delete(First.Id));
	FScenoCable Third;
	TestEqual(TEXT("troisieme cable cree"), static_cast<int32>(AddCable(C, D, FString(), Third)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	TestEqual(TEXT("numero non reutilise"), Third.Label, FString(TEXT("COU-003")));

	// Un libelle fourni (import, reprise d'une etiquette collee) n'est pas remplace.
	FScenoCable Imported;
	TestEqual(TEXT("cable importe cree"), static_cast<int32>(AddCable(D, A, FString(TEXT("SPEC-42")), Imported)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	TestEqual(TEXT("libelle importe conserve"), Imported.Label, FString(TEXT("SPEC-42")));

	FScenoCable Fourth;
	TestEqual(TEXT("quatrieme cable cree"), static_cast<int32>(AddCable(A, C, FString(), Fourth)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	TestEqual(TEXT("compteur avance malgre l'import"), Fourth.Label, FString(TEXT("COU-004")));

	// Le prefixe vient du calque de depart : un cable parti du Jardin ouvre sa propre serie.
	FScenoCable Garden;
	TestEqual(TEXT("cable du jardin cree"), static_cast<int32>(AddCable(E, A, FString(), Garden)),
		static_cast<int32>(EScenoCommandStatus::Applied));
	TestEqual(TEXT("prefixe du calque de depart"), Garden.Label, FString(TEXT("JAR-001")));

	// --- persistance --------------------------------------------------------
	FScenoCable Reloaded;
	TestTrue(TEXT("cable relu"), Cables.GetById(Third.Id, Reloaded));
	TestEqual(TEXT("libelle persiste"), Reloaded.Label, FString(TEXT("COU-003")));

	TArray<FScenoCable> Relisted;
	Cables.ListByProject(Project.Id, Relisted);
	TestEqual(TEXT("cinq cables en base"), Relisted.Num(), 5);
	bool bAllLabelled = true;
	for (const FScenoCable& Cable : Relisted)
	{
		bAllLabelled = bAllLabelled && !Cable.Label.IsEmpty();
	}
	TestTrue(TEXT("chaque cable porte une etiquette"), bAllLabelled);

	// Une mise a jour conserve le libelle : c'est un repere, pas un champ calcule.
	FScenoCable Edited = Reloaded;
	Edited.Notes = TEXT("repere salle");
	TestTrue(TEXT("cable mis a jour"), Cables.Update(Edited));
	FScenoCable AfterUpdate;
	TestTrue(TEXT("cable relu apres mise a jour"), Cables.GetById(Third.Id, AfterUpdate));
	TestEqual(TEXT("libelle inchange apres edition"), AfterUpdate.Label, FString(TEXT("COU-003")));
	TestEqual(TEXT("notes enregistrees"), AfterUpdate.Notes, FString(TEXT("repere salle")));

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
