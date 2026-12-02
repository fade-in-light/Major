// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoSelection.h"

// ---------------------------------------------------------------------------
// Sceno.Selection.Model — selection ordonnee, focus et notifications sans bruit.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoSelectionModelTest, "Sceno.Selection.Model",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoSelectionModelTest::RunTest(const FString& Parameters)
{
	FScenoSelection Selection;

	int32 Notifications = 0;
	Selection.OnChanged().AddLambda([&Notifications](const FScenoSelection&) { ++Notifications; });

	TestTrue(TEXT("selection vide au depart"), Selection.IsEmpty());
	TestFalse(TEXT("aucun focus"), Selection.HasFocus());
	TestEqual(TEXT("focus vide"), Selection.GetFocused(), FString());

	// Selection simple : une entite, focus dessus, une notification.
	Selection.Select(TEXT("fixture-a"));
	TestEqual(TEXT("une entite selectionnee"), Selection.Num(), 1);
	TestTrue(TEXT("entite presente"), Selection.IsSelected(TEXT("fixture-a")));
	TestEqual(TEXT("focus sur l'entite"), Selection.GetFocused(), FString(TEXT("fixture-a")));
	TestEqual(TEXT("une notification"), Notifications, 1);

	// Re-selectionner l'unique entite courante ne change rien et ne notifie pas.
	Selection.Select(TEXT("fixture-a"));
	TestEqual(TEXT("aucune notification inutile"), Notifications, 1);

	// Ajout : le focus suit la derniere entree.
	Selection.Add(TEXT("fixture-b"));
	TestEqual(TEXT("deux entites"), Selection.Num(), 2);
	TestEqual(TEXT("focus sur la derniere"), Selection.GetFocused(), FString(TEXT("fixture-b")));
	TestEqual(TEXT("deux notifications"), Notifications, 2);

	// Ajout d'un doublon : ignore.
	Selection.Add(TEXT("fixture-b"));
	TestEqual(TEXT("doublon ignore"), Selection.Num(), 2);
	TestEqual(TEXT("pas de notification sur doublon"), Notifications, 2);

	// Re-selection d'une entite seule : remplace toute la selection.
	Selection.Select(TEXT("fixture-c"));
	TestEqual(TEXT("selection remplacee"), Selection.Num(), 1);
	TestFalse(TEXT("ancienne entite retiree"), Selection.IsSelected(TEXT("fixture-a")));

	// Toggle : retire si present, ajoute sinon.
	Selection.Add(TEXT("fixture-d"));
	Selection.Toggle(TEXT("fixture-d"));
	TestFalse(TEXT("toggle retire l'entite"), Selection.IsSelected(TEXT("fixture-d")));
	TestEqual(TEXT("focus retombe sur la restante"), Selection.GetFocused(), FString(TEXT("fixture-c")));

	// Retirer le focus reporte le focus, pas sur une entite disparue.
	Selection.Add(TEXT("fixture-e"));
	Selection.Remove(TEXT("fixture-e"));
	TestEqual(TEXT("focus reporte"), Selection.GetFocused(), FString(TEXT("fixture-c")));

	// Set : doublons et vides filtres, ordre conserve.
	Selection.Set({ TEXT("x"), TEXT("y"), TEXT("x"), TEXT("") });
	TestEqual(TEXT("doublons et vides filtres"), Selection.Num(), 2);
	TestEqual(TEXT("focus sur le dernier"), Selection.GetFocused(), FString(TEXT("y")));

	// Set identique : aucune notification.
	const int32 BeforeSet = Notifications;
	Selection.Set({ TEXT("x"), TEXT("y") });
	TestEqual(TEXT("set identique sans notification"), Notifications, BeforeSet);

	// Clear.
	Selection.Clear();
	TestTrue(TEXT("selection videe"), Selection.IsEmpty());
	TestFalse(TEXT("focus perdu"), Selection.HasFocus());
	TestEqual(TEXT("focus vide apres clear"), Selection.GetFocused(), FString());

	// Clear sur une selection deja vide : pas de notification.
	const int32 BeforeClear = Notifications;
	Selection.Clear();
	TestEqual(TEXT("clear sans effet sans notification"), Notifications, BeforeClear);

	TestTrue(TEXT("resume lisible"), Selection.Describe().Contains(TEXT("selection=0")));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
