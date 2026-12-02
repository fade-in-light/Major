// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Scene/ScenoAccessoryWorkspace.h"

namespace
{
	FString MakeWorkspaceDatabasePath()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Workspace") /
			FString::Printf(TEXT("ws-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory / TEXT("panels.db"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoAccessoryWorkspaceTest,
	"Sceno.Accessory.Workspace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoAccessoryWorkspaceTest::RunTest(const FString& Parameters)
{
	FScenoAccessoryWorkspace Workspace;
	FString Error;

	if (!TestTrue(TEXT("base ouverte"), Workspace.Open(MakeWorkspaceDatabasePath(),
		TEXT("Démo accessoires"), true, Error)))
	{
		AddError(Error);
		return false;
	}

	const FScenoAccessoryPanelData& Seeded = Workspace.GetData();
	TestEqual(TEXT("trois accessoires de démonstration"), Seeded.AccessoryCount, 3);
	TestEqual(TEXT("trois fixtures"), Seeded.Fixtures.Num(), 3);
	TestEqual(TEXT("trois emplacements occupés"), Seeded.AssignedSlots, 3);
	TestEqual(TEXT("deux fixtures portent un accessoire"), Seeded.FixturesWithAccessory, 2);
	TestEqual(TEXT("la gélatine n'est utilisée qu'une fois"), Seeded.Rows[1].Uses, 1);
	TestTrue(TEXT("la description chiffre la transmission"),
		Seeded.Rows[1].Details.Contains(TEXT("%")) && Seeded.Rows[1].Details.Contains(TEXT("K")));
	TestEqual(TEXT("nature lisible"), Seeded.Rows[1].Kind, FString(TEXT("gélatine")));

	// 1/2 CTB : 6500 K refroidi de 68 mired.
	TestEqual(TEXT("gelatine 1/2 CTB : 11 649 K"),
		FScenoAccessoryWorkspace::KelvinAt6500(-68.0), 11648.7, 1.0);

	// Affectation libre, refus sur un emplacement occupé, vidage.
	// La fixture qui porte déjà deux accessoires sert de reference : l'ordre de `ListByProject`
	// n'est pas garanti, donc on la retrouve par son compte d'emplacements.
	const int32 BusyIndex = Workspace.GetData().Fixtures.IndexOfByPredicate(
		[](const FScenoAccessoryFixtureChoice& Choice) { return Choice.UsedSlots == 2; });
	TestTrue(TEXT("une fixture porte deux accessoires"), BusyIndex != INDEX_NONE);
	const FString BusyFixture = Workspace.GetData().Fixtures[BusyIndex].Id;

	// Une fiche neuve, puis pose : emplacement libre accepte, emplacement pris refuse.
	TestTrue(TEXT("nouvelle gélatine"),
		Workspace.CreateAccessory(EScenoAccessoryKind::Gel, TEXT("CTO 1/2"), TEXT("L204"),
			0.6, 55.0, 0.0, Error));
	TestEqual(TEXT("quatre accessoires"), Workspace.GetData().AccessoryCount, 4);

	const FScenoAccessoryPanelRow* Created = Workspace.GetData().Rows.FindByPredicate(
		[](const FScenoAccessoryPanelRow& Row) { return Row.Name == TEXT("CTO 1/2"); });
	TestNotNull(TEXT("la nouvelle fiche est listée"), Created);
	const FString NewId = Created != nullptr ? Created->Id : FString();

	TestFalse(TEXT("emplacement 1 déjà pris"), Workspace.Assign(NewId, 1, BusyFixture, Error));
	TestTrue(TEXT("le refus est expliqué"), Workspace.GetStatus().Contains(TEXT("Refusé")));

	TestTrue(TEXT("emplacement 4 libre"), Workspace.Assign(NewId, 4, BusyFixture, Error));
	TestEqual(TEXT("quatre emplacements occupés"), Workspace.GetData().AssignedSlots, 4);

	TestTrue(TEXT("vidage de l'emplacement 4"), Workspace.ClearSlot(4, BusyFixture, Error));
	TestEqual(TEXT("retour à trois emplacements"), Workspace.GetData().AssignedSlots, 3);

	// Une fiche portée ne se supprime pas ; une fiche libre, oui.
	TestFalse(TEXT("suppression d'une fiche portée refusée"),
		Workspace.DeleteAccessory(Workspace.GetData().Rows[0].Id, Error));
	TestTrue(TEXT("fiche libre supprimable"), Workspace.DeleteAccessory(NewId, Error));
	TestEqual(TEXT("retour à trois accessoires"), Workspace.GetData().AccessoryCount, 3);

	// Transmission hors bornes : refus, pas de correction silencieuse.
	TestFalse(TEXT("transmission 1,4 refusée"),
		Workspace.CreateAccessory(EScenoAccessoryKind::Gel, TEXT("Trop dense"), TEXT("X"),
			1.4, 0.0, 0.0, Error));

	return true;
}

#endif
