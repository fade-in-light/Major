// Copyright Epic Games, Inc. All Rights Reserved.

#include "Misc/AutomationTest.h"

#include "Commands/ScenoAppCommands.h"
#include "Layout/ScenoLayoutManager.h"
#include "Style/ScenoAppStyle.h"
#include "Widgets/ScenoAppStatusModel.h"

#if WITH_DEV_AUTOMATION_TESTS

// ---------------------------------------------------------------------------
// Sceno.App.Style — le theme expose bien les cles que la fenetre consomme.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoAppStyleTest, "Sceno.App.Style",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoAppStyleTest::RunTest(const FString& Parameters)
{
	FScenoAppStyle::Initialize();
	FScenoAppStyle::Initialize(); // idempotent : ne remplace pas le jeu en place

	TestTrue(TEXT("style initialise"), FScenoAppStyle::IsInitialized());

	const FScenoAppStyle& Style = FScenoAppStyle::Get();
	TestNotNull(TEXT("fond de panneau"), Style.GetBrush(FScenoAppStyle::PanelBackgroundKey));
	TestNotNull(TEXT("bordure de panneau"), Style.GetBrush(FScenoAppStyle::PanelBorderKey));
	TestNotNull(TEXT("fond de barre d'outils"), Style.GetBrush(FScenoAppStyle::ToolbarBackgroundKey));

	const FLinearColor Accent = Style.GetColor(FScenoAppStyle::AccentColorKey);
	TestTrue(TEXT("accent chaud (R eleve, B bas)"), Accent.R > 0.9f && Accent.B < 0.2f);

	const FLinearColor TextColor = Style.GetColor(FScenoAppStyle::TextColorKey);
	const FLinearColor MutedColor = Style.GetColor(FScenoAppStyle::MutedTextColorKey);
	TestTrue(TEXT("texte lisible sur fond sombre"), TextColor.GetLuminance() > 0.6f);
	TestTrue(TEXT("texte attenue plus sombre que le texte"), MutedColor.GetLuminance() < TextColor.GetLuminance());

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.App.Commands — toutes les commandes existent et grisent correctement.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoAppCommandsTest, "Sceno.App.Commands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoAppCommandsTest::RunTest(const FString& Parameters)
{
	if (!FScenoAppCommands::IsRegistered())
	{
		FScenoAppCommands::Register();
	}

	const FScenoAppCommands& Commands = FScenoAppCommands::Get();

	TestTrue(TEXT("Fichier / Nouveau"), Commands.NewProject.IsValid());
	TestTrue(TEXT("Fichier / Ouvrir"), Commands.OpenProject.IsValid());
	TestTrue(TEXT("Fichier / Enregistrer"), Commands.SaveProject.IsValid());
	TestTrue(TEXT("Edition / Annuler"), Commands.Undo.IsValid());
	TestTrue(TEXT("Edition / Retablir"), Commands.Redo.IsValid());
	TestTrue(TEXT("Edition / Supprimer"), Commands.DeleteSelection.IsValid());
	TestTrue(TEXT("Scene / Ajouter une fixture"), Commands.AddFixture.IsValid());
	TestTrue(TEXT("Affichage / Grille"), Commands.ToggleGrid.IsValid());
	TestTrue(TEXT("Affichage / Reinitialiser"), Commands.ResetLayout.IsValid());
	TestTrue(TEXT("Aide / A propos"), Commands.About.IsValid());

	// Les raccourcis attendus par E04.
	TestTrue(TEXT("Annuler = Ctrl+Z"),
		Commands.Undo.IsValid() && Commands.Undo->HasDefaultChord(FInputChord(EModifierKey::Control, EKeys::Z)));
	TestTrue(TEXT("Enregistrer = Ctrl+S"),
		Commands.SaveProject.IsValid() && Commands.SaveProject->HasDefaultChord(FInputChord(EModifierKey::Control, EKeys::S)));
	TestTrue(TEXT("Supprimer = Suppr"),
		Commands.DeleteSelection.IsValid() && Commands.DeleteSelection->HasDefaultChord(FInputChord(EKeys::Delete)));

	// Regles d'activation : actions vides, on ne teste que le grisage.
	TSharedRef<FUICommandList> List = MakeShared<FUICommandList>();
	FScenoAppActionSet Actions;
	BindScenoAppCommands(List, Actions);

	ScenoAppContext::Reset();
	TestFalse(TEXT("Enregistrer grise sans projet"),
		List->CanExecuteAction(Commands.SaveProject.ToSharedRef()));
	TestFalse(TEXT("Supprimer grise sans selection"),
		List->CanExecuteAction(Commands.DeleteSelection.ToSharedRef()));
	TestFalse(TEXT("Annuler grise sans historique"),
		List->CanExecuteAction(Commands.Undo.ToSharedRef()));
	TestTrue(TEXT("Nouveau toujours actif"),
		List->CanExecuteAction(Commands.NewProject.ToSharedRef()));
	TestTrue(TEXT("A propos toujours actif"),
		List->CanExecuteAction(Commands.About.ToSharedRef()));

	FScenoAppContext Open;
	Open.bProjectOpen = true;
	Open.bHasSelection = true;
	Open.bCanUndo = true;
	ScenoAppContext::Set(Open);

	TestTrue(TEXT("Enregistrer actif avec projet"),
		List->CanExecuteAction(Commands.SaveProject.ToSharedRef()));
	TestTrue(TEXT("Supprimer actif avec selection"),
		List->CanExecuteAction(Commands.DeleteSelection.ToSharedRef()));
	TestTrue(TEXT("Annuler actif avec historique"),
		List->CanExecuteAction(Commands.Undo.ToSharedRef()));
	TestFalse(TEXT("Retablir reste grise"),
		List->CanExecuteAction(Commands.Redo.ToSharedRef()));

	ScenoAppContext::Reset();
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.App.Layout — quatre panneaux, quatre zones, disposition persistable.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoAppLayoutTest, "Sceno.App.Layout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoAppLayoutTest::RunTest(const FString& Parameters)
{
	FScenoLayoutManager Manager;

	TestEqual(TEXT("quatre panneaux"), Manager.GetPanels().Num(), 4);
	TestEqual(TEXT("quatre zones"), FScenoLayoutManager::NumAreas(), 4);

	TSet<FName> Ids;
	TSet<uint8> Areas;
	for (const FScenoPanelDescriptor& Panel : Manager.GetPanels())
	{
		Ids.Add(Panel.Id);
		Areas.Add(static_cast<uint8>(Panel.Area));
	}
	TestEqual(TEXT("identifiants uniques"), Ids.Num(), 4);
	TestEqual(TEXT("une zone par panneau"), Areas.Num(), 4);
	TestTrue(TEXT("viewport au centre"),
		Manager.GetPanels()[1].Area == EScenoPanelArea::Center);

	const FString Serialized = Manager.SerializePanels();
	TestFalse(TEXT("disposition serialisee non vide"), Serialized.IsEmpty());

	FScenoLayoutManager Reloaded;
	FString Error;
	TestTrue(TEXT("relecture acceptee"), Reloaded.DeserializePanels(Serialized, Error));
	TestEqual(TEXT("relecture identique"), Reloaded.SerializePanels(), Serialized);
	TestTrue(TEXT("aucune erreur"), Error.IsEmpty());

	// Refus : on garde la disposition precedente intacte.
	TestFalse(TEXT("disposition vide refusee"), Reloaded.DeserializePanels(TEXT(""), Error));
	TestFalse(TEXT("erreur expliquee (vide)"), Error.IsEmpty());

	TestFalse(TEXT("panneau manquant refuse"),
		Reloaded.DeserializePanels(TEXT("Sceno.Panel.Viewport@1"), Error));
	TestEqual(TEXT("panneau manquant : disposition conservee"), Reloaded.SerializePanels(), Serialized);

	TestFalse(TEXT("panneau duplique refuse"),
		Reloaded.DeserializePanels(
			TEXT("Sceno.Panel.Viewport@1;Sceno.Panel.Viewport@1;Sceno.Panel.Inspector@2;Sceno.Panel.Timeline@3"),
			Error));
	TestTrue(TEXT("duplication signalee"), Error.Contains(TEXT("duplique")));

	TestFalse(TEXT("panneau inconnu refuse"),
		Reloaded.DeserializePanels(
			TEXT("Sceno.Panel.SceneExplorer@0;Sceno.Panel.Viewport@1;Sceno.Panel.Inspector@2;Sceno.Panel.Inconnu@3"),
			Error));
	TestTrue(TEXT("inconnu signale"), Error.Contains(TEXT("inconnu")));

	TestFalse(TEXT("zone hors bornes refusee"),
		Reloaded.DeserializePanels(
			TEXT("Sceno.Panel.SceneExplorer@0;Sceno.Panel.Viewport@1;Sceno.Panel.Inspector@2;Sceno.Panel.Timeline@9"),
			Error));
	TestTrue(TEXT("zone signalee"), Error.Contains(TEXT("zone")));

	TestTrue(TEXT("repli par zone accepte"),
		Reloaded.DeserializePanels(
			TEXT("Sceno.Panel.SceneExplorer@2;Sceno.Panel.Viewport@0;Sceno.Panel.Inspector@1;Sceno.Panel.Timeline@3"),
			Error));
	TestTrue(TEXT("zone appliquee"),
		Reloaded.GetPanels()[0].Area == EScenoPanelArea::Right);

	// Disposition reelle pour FTabManager : construite sans erreur.
	TestNotNull(TEXT("disposition Slate construite"), &Manager.BuildLayout().Get());

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.App.Status — modele de barre de statut.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoAppStatusTest, "Sceno.App.Status",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoAppStatusTest::RunTest(const FString& Parameters)
{
	FScenoAppStatusModel Model;

	int32 Changes = 0;
	Model.OnChanged().AddLambda([&Changes]() { ++Changes; });

	TestTrue(TEXT("repos sans message"), Model.GetMessage().IsEmpty());
	TestFalse(TEXT("repos non occupe"), Model.IsBusy());

	Model.SetMessage(FText::FromString(TEXT("Import en cours")));
	TestEqual(TEXT("message pose"), Model.GetMessage().ToString(), FString(TEXT("Import en cours")));
	TestEqual(TEXT("un changement notifie"), Changes, 1);

	Model.SetBusy(true);
	TestTrue(TEXT("occupe"), Model.IsBusy());
	TestEqual(TEXT("deuxieme changement notifie"), Changes, 2);

	Model.SetBusy(true); // sans effet : pas de notification inutile
	TestEqual(TEXT("etat inchange sans notification"), Changes, 2);

	Model.Clear();
	TestTrue(TEXT("message efface"), Model.GetMessage().IsEmpty());
	TestFalse(TEXT("occupation retombee"), Model.IsBusy());
	TestEqual(TEXT("troisieme changement notifie"), Changes, 3);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
