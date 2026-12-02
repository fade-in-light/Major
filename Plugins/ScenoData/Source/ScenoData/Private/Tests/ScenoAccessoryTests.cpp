// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoAccessoryRepo.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Scene/ScenoAccessoryCommands.h"
#include "Scene/ScenoAccessoryModel.h"

namespace
{
	FString MakeAccTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Accessory") /
			FString::Printf(TEXT("acc-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	FScenoAccessory MakeGobo(const FString& ProjectId)
	{
		FScenoAccessory Accessory;
		Accessory.ProjectId = ProjectId;
		Accessory.Kind = EScenoAccessoryKind::Gobo;
		Accessory.Name = TEXT("Breakup 3");
		Accessory.Reference = TEXT("R311");
		Accessory.Transmission = 0.7;
		Accessory.Image = TEXT("gobo.breakup");
		return Accessory;
	}

	FScenoAccessory MakeGel(const FString& ProjectId)
	{
		FScenoAccessory Accessory;
		Accessory.ProjectId = ProjectId;
		Accessory.Kind = EScenoAccessoryKind::Gel;
		Accessory.Name = TEXT("1/2 CTB");
		Accessory.Reference = TEXT("L202");
		Accessory.Transmission = 0.5;
		Accessory.MiredShift = -68.0;
		return Accessory;
	}

	FScenoAccessory MakeDiffuser(const FString& ProjectId)
	{
		FScenoAccessory Accessory;
		Accessory.ProjectId = ProjectId;
		Accessory.Kind = EScenoAccessoryKind::Diffuser;
		Accessory.Name = TEXT("Frost 45");
		Accessory.Reference = TEXT("F45");
		Accessory.Transmission = 0.9;
		Accessory.AngleDegrees = 45.0;
		return Accessory;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Accessory.Model — photometrie des accessoires, valeurs chiffrees.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoAccessoryModelTest, "Sceno.Accessory.Model",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoAccessoryModelTest::RunTest(const FString& Parameters)
{
	const FString ProjectId = TEXT("project.accessory.model");

	// --- gelatine 1/2 CTB : refroidit et perd la moitie du flux ------------
	const FScenoAccessory Gel = MakeGel(ProjectId);
	const FScenoAccessoryEffect GelEffect =
		ScenoAccessories::EvaluateOne(Gel, ScenoAccessories::ReferenceKelvin, 25.0);

	// 6500 K = 153,85 mired ; -68 mired -> 85,85 mired -> 11648,7 K.
	TestEqual(TEXT("transmission de la gelatine"), static_cast<float>(GelEffect.Transmission), 0.5f, 1e-4f);
	TestEqual(TEXT("kelvin apres 1/2 CTB"), static_cast<float>(GelEffect.Kelvin), 11648.7f, 1.0f);
	TestEqual(TEXT("lux reduits de moitie"), static_cast<float>(GelEffect.Lux(1000.0)), 500.0f, 0.01f);
	TestTrue(TEXT("la gelatine ne touche pas l'angle"),
		FMath::IsNearlyEqual(GelEffect.BeamAngleDegrees, 25.0, 1e-6));

	// --- diffuseur : elargit et remplace l'angle ---------------------------
	const FScenoAccessoryEffect Diffused =
		ScenoAccessories::EvaluateOne(MakeDiffuser(ProjectId), ScenoAccessories::ReferenceKelvin, 25.0);
	TestEqual(TEXT("angle elargi"), static_cast<float>(Diffused.BeamAngleDegrees), 45.0f, 1e-4f);
	TestEqual(TEXT("transmission du frost"), static_cast<float>(Diffused.Transmission), 0.9f, 1e-4f);

	// --- gobo : coupe le faisceau mais ne colore pas ------------------------
	const FScenoAccessoryEffect GoboSingle =
		ScenoAccessories::EvaluateOne(MakeGobo(ProjectId), 6000.0, 20.0);
	TestEqual(TEXT("un gobo"), GoboSingle.GoboCount, 1);
	TestEqual(TEXT("gobo = perte"), static_cast<float>(GoboSingle.Transmission), 0.7f, 1e-4f);
	TestEqual(TEXT("gobo ne change pas la couleur"), static_cast<float>(GoboSingle.Kelvin), 6000.0f, 0.5f);

	// --- empilement ---------------------------------------------------------
	TArray<FScenoAccessory> Stack;
	Stack.Add(MakeGel(ProjectId));
	Stack.Add(MakeDiffuser(ProjectId));
	Stack.Add(MakeGobo(ProjectId));

	const FScenoAccessoryEffect Combined =
		ScenoAccessories::Evaluate(Stack, ScenoAccessories::ReferenceKelvin, 25.0);
	TestEqual(TEXT("transmissions multipliees"), static_cast<float>(Combined.Transmission), 0.315f, 1e-4f);
	TestEqual(TEXT("lux combines"), static_cast<float>(Combined.Lux(1000.0)), 315.0f, 0.01f);
	TestEqual(TEXT("angle : le plus large gagne"), static_cast<float>(Combined.BeamAngleDegrees), 45.0f, 1e-4f);
	TestEqual(TEXT("un gobo dans la pile"), Combined.GoboCount, 1);
	TestTrue(TEXT("effet visible"), Combined.HasVisibleEffect());

	// --- two gelatins add in mired, not in kelvins --------------------------
	FScenoAccessory HalfCtbA = MakeGel(ProjectId);
	HalfCtbA.MiredShift = -34.0;
	FScenoAccessory HalfCtbB = MakeGel(ProjectId);
	HalfCtbB.MiredShift = -34.0;
	HalfCtbB.Transmission = 1.0;

	TArray<FScenoAccessory> TwoGels;
	TwoGels.Add(HalfCtbA);
	TwoGels.Add(HalfCtbB);
	const FScenoAccessoryEffect TwoGelEffect =
		ScenoAccessories::Evaluate(TwoGels, ScenoAccessories::ReferenceKelvin, 25.0);
	// 153,85 - 68 = 85,85 mired -> 11648,7 K ; deux fois -34 doivent y arriver.
	TestEqual(TEXT("deux gels -34 = un gel -68"),
		static_cast<float>(TwoGelEffect.Kelvin), 11648.7f, 1.0f);

	// --- iris ---------------------------------------------------------------
	FScenoAccessory Iris;
	Iris.ProjectId = ProjectId;
	Iris.Kind = EScenoAccessoryKind::Iris;
	Iris.Name = TEXT("Iris");
	Iris.Transmission = 1.0;
	const FScenoAccessoryEffect IrisEffect =
		ScenoAccessories::EvaluateOne(Iris, ScenoAccessories::ReferenceKelvin, 25.0);
	TestTrue(TEXT("iris signale"), IrisEffect.bHasIris);
	TestEqual(TEXT("iris ne perd pas de flux declare"), static_cast<float>(IrisEffect.Transmission), 1.0f, 1e-6f);

	// --- texte <-> nature ---------------------------------------------------
	EScenoAccessoryKind Kind = EScenoAccessoryKind::Iris;
	TestTrue(TEXT("diffuseur relu"), ScenoAccessoryKinds::FromString(TEXT("diffuser"), Kind));
	TestEqual(TEXT("nature relue"), static_cast<int32>(Kind), static_cast<int32>(EScenoAccessoryKind::Diffuser));
	TestFalse(TEXT("nature inconnue refusee"), ScenoAccessoryKinds::FromString(TEXT("laser"), Kind));

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Accessory.Commands — bibliotheque, emplacements, change sets, undo,
// refus et persistance.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoAccessoryCommandsTest, "Sceno.Accessory.Commands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoAccessoryCommandsTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeAccTestDirectory();
	const FString DatabasePath = Directory / TEXT("accessory.db");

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
	Project.Name = TEXT("Projet accessoires");
	FScenoLayer Layer;
	Layer.Name = TEXT("Scene");
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.accessory");
	Type.Name = TEXT("Fixture accessoires");
	Type.Footprint = 16;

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

	FScenoFixture Fixture;
	Fixture.ProjectId = Project.Id;
	Fixture.LayerId = Layer.Id;
	Fixture.TypeId = Type.Id;
	Fixture.DmxMode = TEXT("Basic");
	Fixture.Universe = 1;
	Fixture.Address = 1;
	if (!TestTrue(TEXT("fixture"), Fixtures.Insert(Fixture)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoChangeBus Bus;
	FScenoUndoStack Undo(Database, Bus);
	FScenoAccessoryCommands Commands(Database, Bus);
	Commands.SetUndoStack(&Undo);
	FScenoAccessoryRepo Repo(Database);

	// --- creation -----------------------------------------------------------
	FScenoAccessory Gobo = MakeGobo(Project.Id);
	FScenoAccessory Gel = MakeGel(Project.Id);
	FScenoAccessory Diffuser = MakeDiffuser(Project.Id);

	TestEqual(TEXT("gobo cree"), Commands.CreateAccessory(Gobo, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("gelatine creee"), Commands.CreateAccessory(Gel, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("diffuseur cree"), Commands.CreateAccessory(Diffuser, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("3 accessoires"), Repo.ListByProject(Project.Id).Num(), 3);

	// --- validations --------------------------------------------------------
	FScenoAccessory Broken = MakeGel(Project.Id);
	Broken.Name = TEXT("Transmission impossible");
	Broken.Transmission = 1.4;
	TestEqual(TEXT("transmission 1.4 refusee"),
		Commands.CreateAccessory(Broken, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	FScenoAccessory NegativeAngle = MakeDiffuser(Project.Id);
	NegativeAngle.Name = TEXT("Angle negatif");
	NegativeAngle.AngleDegrees = -10.0;
	TestEqual(TEXT("angle negatif refuse"),
		Commands.CreateAccessory(NegativeAngle, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	FScenoAccessory NoName = MakeGobo(Project.Id);
	NoName.Name = TEXT("   ");
	TestEqual(TEXT("nom vide refuse"),
		Commands.CreateAccessory(NoName, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);
	TestEqual(TEXT("toujours 3 accessoires"), Repo.ListByProject(Project.Id).Num(), 3);

	// --- emplacements -------------------------------------------------------
	const int32 UndoBeforeAssign = Undo.NumUndo();
	TestEqual(TEXT("gelatine posee emplacement 1"),
		Commands.AssignToFixture(Fixture.Id, 1, Gel.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	FString Occupant;
	TestTrue(TEXT("emplacement 1 occupe"), Repo.GetFixtureSlot(Fixture.Id, 1, Occupant));
	TestEqual(TEXT("bon accessoire"), Occupant, Gel.Id);
	TestEqual(TEXT("une pose = une entree"), Undo.NumUndo(), UndoBeforeAssign + 1);

	TestEqual(TEXT("emplacement deja occupe refuse"),
		Commands.AssignToFixture(Fixture.Id, 1, Diffuser.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);
	TestEqual(TEXT("emplacement hors 1..4 refuse"),
		Commands.AssignToFixture(Fixture.Id, 5, Diffuser.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	TestEqual(TEXT("diffuseur pose emplacement 2"),
		Commands.AssignToFixture(Fixture.Id, 2, Diffuser.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("gobo pose emplacement 3"),
		Commands.AssignToFixture(Fixture.Id, 3, Gobo.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);

	TestEqual(TEXT("3 accessoires sur la fixture"), Repo.ListForFixture(Fixture.Id).Num(), 3);

	// --- undo / redo d'un emplacement --------------------------------------
	if (TestTrue(TEXT("undo du gobo"), Undo.Undo(Error)))
	{
		TestEqual(TEXT("2 accessoires apres undo"), Repo.ListForFixture(Fixture.Id).Num(), 2);
	}
	if (TestTrue(TEXT("redo du gobo"), Undo.Redo(Error)))
	{
		TArray<FScenoAccessory> Loaded = Repo.ListForFixture(Fixture.Id);
		TestEqual(TEXT("3 accessoires apres redo"), Loaded.Num(), 3);
		bool bGoboBack = false;
		for (const FScenoAccessory& Item : Loaded)
		{
			bGoboBack |= Item.Id == Gobo.Id;
		}
		TestTrue(TEXT("bon gobo repose"), bGoboBack);
	}

	// --- la fiche portee ne se supprime pas --------------------------------
	TestEqual(TEXT("suppression d'un accessoire porte refuse"),
		Commands.DeleteAccessory(Gel.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);
	TestEqual(TEXT("3 accessoires toujours en bibliotheque"), Repo.ListByProject(Project.Id).Num(), 3);

	// --- retrait puis suppression ------------------------------------------
	TestEqual(TEXT("emplacement vide"),
		Commands.ClearFixtureSlot(Fixture.Id, 1, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestFalse(TEXT("emplacement 1 libre"), Repo.GetFixtureSlot(Fixture.Id, 1, Occupant));

	if (TestTrue(TEXT("undo du retrait"), Undo.Undo(Error)))
	{
		TestTrue(TEXT("gelatine revenue"), Repo.GetFixtureSlot(Fixture.Id, 1, Occupant));
		TestEqual(TEXT("bon accessoire apres undo"), Occupant, Gel.Id);
	}

	// --- changement de transmission puis undo ------------------------------
	TestEqual(TEXT("transmission changee"),
		Commands.SetTransmission(Gel.Id, 0.35, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	FScenoAccessory Reload;
	TestTrue(TEXT("relecture"), Repo.GetById(Gel.Id, Reload));
	TestEqual(TEXT("transmission ecrite"), static_cast<float>(Reload.Transmission), 0.35f, 1e-4f);
	TestTrue(TEXT("undo de la transmission"), Undo.Undo(Error));
	TestTrue(TEXT("relecture apres undo"), Repo.GetById(Gel.Id, Reload));
	TestEqual(TEXT("transmission restauree"), static_cast<float>(Reload.Transmission), 0.5f, 1e-4f);

	TestEqual(TEXT("transmission 1.2 refusee sur une fiche existante"),
		Commands.SetTransmission(Gel.Id, 1.2, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Rejected);

	// --- persistance --------------------------------------------------------
	Database.Close();
	if (!TestTrue(TEXT("base rouverte"), Database.Open(DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoAccessoryRepo Reopened(Database);
	TestEqual(TEXT("3 accessoires apres rechargement"), Reopened.ListByProject(Project.Id).Num(), 3);
	FScenoAccessory GelReload;
	TestTrue(TEXT("gelatine relue"), Reopened.GetById(Gel.Id, GelReload));
	TestEqual(TEXT("transmission persistee"), static_cast<float>(GelReload.Transmission), 0.5f, 1e-4f);
	TestEqual(TEXT("mired persiste"), static_cast<float>(GelReload.MiredShift), -68.0f, 1e-4f);
	TestEqual(TEXT("emplacements persistes"), Reopened.ListForFixture(Fixture.Id).Num(), 3);

	// --- suppression quand plus personne ne la porte ----------------------
	TestEqual(TEXT("retrait de la gelatine"),
		Commands.ClearFixtureSlot(Fixture.Id, 1, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestEqual(TEXT("suppression acceptee"),
		Commands.DeleteAccessory(Gel.Id, EScenoChangeOrigin::Listing, Error),
		EScenoCommandStatus::Applied);
	TestFalse(TEXT("fiche supprimee"), Repo.GetById(Gel.Id, Reload));

	if (TestTrue(TEXT("undo de la suppression"), Undo.Undo(Error)))
	{
		FScenoAccessory Restored;
		if (TestTrue(TEXT("fiche restauree"), Repo.GetById(Gel.Id, Restored)))
		{
			TestEqual(TEXT("nom restaure"), Restored.Name, FString(TEXT("1/2 CTB")));
			TestEqual(TEXT("transmission restauree"), static_cast<float>(Restored.Transmission), 0.5f, 1e-4f);
			TestEqual(TEXT("nature restauree"), static_cast<int32>(Restored.Kind),
				static_cast<int32>(EScenoAccessoryKind::Gel));
		}
	}

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
