// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Layout/ScenoLayoutManager.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/ScenoAppStatusModel.h"

class FMenuBuilder;
class FTabManager;
class SDockTab;
class STextBlock;
class SWindow;
class FSpawnTabArgs;

/**
 * Fenetre principale de l'application (E04) : barre de menus, barre d'outils,
 * quatre panneaux dockables (FTabManager) et barre de statut.
 *
 * Hebergee par l'editeur tant que E01 (scission runtime/editeur) n'est pas faite :
 * `OpenWindow` cree une `SWindow` Slate independante, mais le module reste de type
 * Editor. Les panneaux affichent pour l'instant un contenu d'attente ; E05 et E06
 * y brancheront les vrais widgets.
 */
class SCENOAPP_API SScenoMainWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SScenoMainWindow)
		: _StatusModel(nullptr)
	{}
		/** Modele de statut partage ; un modele neuf est cree si absent. */
		SLATE_ARGUMENT(TSharedPtr<FScenoAppStatusModel>, StatusModel)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Ouvre la fenetre dans l'application Slate et renvoie la fenetre creee. */
	static TSharedPtr<SWindow> OpenWindow();

	const FScenoLayoutManager& GetLayoutManager() const { return *LayoutManager; }
	TSharedPtr<FScenoAppStatusModel> GetStatusModel() const { return StatusModel; }

	/** Ecrit un message dans la barre de statut et le journalise. */
	void SetStatusMessage(const FText& Message);

private:
	TSharedRef<SDockTab> SpawnPanelTab(const FSpawnTabArgs& Args, FName PanelId);
	TSharedRef<SWidget> MakeMenuBar();
	TSharedRef<SWidget> MakeToolBar();
	TSharedRef<SWidget> MakeStatusBar();

	void FillFileMenu(FMenuBuilder& Builder);
	void FillEditMenu(FMenuBuilder& Builder);
	void FillSceneMenu(FMenuBuilder& Builder);
	void FillViewMenu(FMenuBuilder& Builder);
	void FillHelpMenu(FMenuBuilder& Builder);

	void OnResetLayout();
	TSharedRef<SWidget> MakePanelPlaceholder(FName PanelId);

	TSharedPtr<SDockTab> OwnerTab;
	TSharedPtr<FTabManager> TabManager;
	TSharedPtr<FScenoLayoutManager> LayoutManager;
	TSharedPtr<FScenoAppStatusModel> StatusModel;
	TSharedPtr<FUICommandList> CommandList;
	TSharedPtr<STextBlock> StatusTextBlock;
};
