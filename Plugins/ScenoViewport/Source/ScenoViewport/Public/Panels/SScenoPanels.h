// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Scene/ScenoAccessoryWorkspace.h"
#include "Widgets/SCompoundWidget.h"

/**
 * Panneaux « Accessoires » (E15) et « Import MVR » (E13), en Slate runtime.
 *
 * Le widget ne decide de rien : chaque bouton appelle `FScenoAccessoryWorkspace` ou
 * `FScenoMvrImporter` et reaffiche l'instantane. C'est pourquoi la logique des deux etapes est
 * testable sans fenetre, et pourquoi ce panneau peut etre deplace dans l'editeur sans etre
 * reecrit.
 */
class SCENOVIEWPORT_API SSCenoPanels : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SSCenoPanels) {}
		/** Espace de travail ouvert (bibliotheque + base du projet). */
		SLATE_ARGUMENT(TSharedPtr<FScenoAccessoryWorkspace>, Workspace)
		/** Fichier propose dans l'onglet d'import MVR. */
		SLATE_ARGUMENT(FString, InitialMvrPath)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Ouvre l'onglet d'import MVR (utilise par la preuve `-ScenoProof`). */
	void ShowMvrTab();
	/** Analyse le fichier affiche et remplit le rapport (meme chemin que le bouton Analytiser). */
	void AnalyzeCurrentMvr();

private:
	// --- onglets ----------------------------------------------------------
	FReply OnSelectAccessoryTab();
	FReply OnSelectMvrTab();

	// --- accessoires ------------------------------------------------------
	void RefreshFromWorkspace();
	FReply OnCreateGobo();
	FReply OnCreateGel();
	FReply OnCreateDiffuser();
	FReply OnSelectAccessory(FString AccessoryId);
	FReply OnSelectFixture(int32 FixtureIndex);
	FReply OnSelectSlot(int32 Slot);
	FReply OnAssign();
	FReply OnClearSlot();
	FReply OnDeleteAccessory();

	TSharedRef<class SWidget> MakeAccessoryRow(const FScenoAccessoryPanelRow& Row);

	// --- import MVR -------------------------------------------------------
	void OnMvrPathCommitted(const FText& Text, ETextCommit::Type CommitType);
	FReply OnAnalyzeMvr();
	FReply OnImportMvr();
	void Analyze(const FString& Path, bool bAlsoImport);

	TSharedPtr<FScenoAccessoryWorkspace> Workspace;
	FScenoAccessoryPanelData Data;

	FString SelectedAccessoryId;
	int32 SelectedFixtureIndex = 0;
	int32 SelectedSlot = 1;

	FString MvrPath;
	FString MvrResult;

	TSharedPtr<class SWidgetSwitcher> Tabs;
	TSharedPtr<class SVerticalBox> AccessoryList;
	TSharedPtr<class STextBlock> AccessorySummary;
	TSharedPtr<class STextBlock> AccessoryDetails;
	TSharedPtr<class STextBlock> StatusLine;
	TSharedPtr<class STextBlock> MvrResultText;
};
