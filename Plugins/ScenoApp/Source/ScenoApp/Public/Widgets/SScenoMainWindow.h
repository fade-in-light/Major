// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Layout/ScenoLayoutManager.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/ScenoAppStatusModel.h"

class FMenuBuilder;
class FScenoProjectManager;
class FScenoSelection;
class FScenoSettings;
class FScenoUndoService;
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
		/** Gestionnaire de projets partage ; un gestionnaire neuf est cree si absent. */
		SLATE_ARGUMENT(TSharedPtr<FScenoProjectManager>, ProjectManager)
		/** Undo/redo global partage ; un service neuf est cree si absent. */
		SLATE_ARGUMENT(TSharedPtr<FScenoUndoService>, UndoService)
		/** Selection partagee ; une selection neuve est creee si absente. */
		SLATE_ARGUMENT(TSharedPtr<FScenoSelection>, SelectionModel)
		/** Preferences applicatives (dossiers des dialogues, langue). */
		SLATE_ARGUMENT(TSharedPtr<FScenoSettings>, SettingsModel)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SScenoMainWindow() override;

	/** Ouvre la fenetre dans l'application Slate et renvoie la fenetre creee. */
	static TSharedPtr<SWindow> OpenWindow(TSharedPtr<FScenoProjectManager> InProjectManager = nullptr,
		TSharedPtr<FScenoUndoService> InUndoService = nullptr,
		TSharedPtr<FScenoSelection> InSelection = nullptr,
		TSharedPtr<FScenoSettings> InSettings = nullptr);

	/** Renseigne la fenetre hote : sert au titre et aux dialogues. */
	void SetOwnerWindow(const TSharedPtr<SWindow>& InWindow);

	/** Titre "ScenoSuite — <projet> *" a partir du gestionnaire. */
	void UpdateWindowTitle();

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

	void OnNewProject();
	void OnOpenProject();
	void OnSaveProject();
	void OpenProjectPath(const FString& ArchivePath);
	void CloseProject();
	void ReportProjectResult(bool bOk, const FString& Error);
	void RefreshAppContext();

	/** Dialogue natif en editeur ; faux hors editeur (commandes console alors). */
	bool PickArchive(FString& OutPath, bool bSave);

	void OnSelectionChanged(const FScenoSelection& Model);

	TSharedPtr<FScenoProjectManager> Projects;
	TSharedPtr<FScenoUndoService> Undo;
	TSharedPtr<FScenoSelection> Selection;
	TSharedPtr<FScenoSettings> Settings;
	FDelegateHandle SelectionChangedHandle;
	TWeakPtr<SWindow> OwnerWindow;

	TSharedPtr<SDockTab> OwnerTab;
	TSharedPtr<FTabManager> TabManager;
	TSharedPtr<FScenoLayoutManager> LayoutManager;
	TSharedPtr<FScenoAppStatusModel> StatusModel;
	TSharedPtr<FUICommandList> CommandList;
	TSharedPtr<STextBlock> StatusTextBlock;
};
