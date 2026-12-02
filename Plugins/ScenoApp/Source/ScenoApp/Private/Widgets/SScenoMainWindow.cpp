// Copyright Epic Games, Inc. All Rights Reserved.

#include "Widgets/SScenoMainWindow.h"

#include "Misc/Paths.h"
#include "Binding/ScenoSelection.h"
#include "ScenoSettings.h"
#include "Project/ScenoProjectManager.h"
#include "Project/ScenoUndoService.h"

#if WITH_EDITOR
#include "DesktopPlatformModule.h"
#include "IDesktopPlatform.h"
#endif

#include "Commands/ScenoAppCommands.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/LayoutService.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "ScenoLogs.h"
#include "Style/ScenoAppStyle.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Images/SThrobber.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ScenoApp"

namespace
{
	/**
	 * Fichier de disposition propre a l'application, dans Saved/Config.
	 * Il ne depend pas de l'editeur : la fenetre doit pouvoir tourner en runtime.
	 */
	FString ScenoLayoutIniFile()
	{
		return FPaths::ProjectSavedDir() / TEXT("Config/ScenoAppLayout.ini");
	}
}

void SScenoMainWindow::Construct(const FArguments& InArgs)
{
	LayoutManager = MakeShared<FScenoLayoutManager>();
	StatusModel = InArgs._StatusModel.IsValid() ? InArgs._StatusModel : MakeShared<FScenoAppStatusModel>();
	Projects = InArgs._ProjectManager.IsValid() ? InArgs._ProjectManager : MakeShared<FScenoProjectManager>();
	Undo = InArgs._UndoService.IsValid() ? InArgs._UndoService : MakeShared<FScenoUndoService>();
	Selection = InArgs._SelectionModel.IsValid() ? InArgs._SelectionModel : MakeShared<FScenoSelection>();
	Settings = InArgs._SettingsModel.IsValid() ? InArgs._SettingsModel : MakeShared<FScenoSettings>();
	SelectionChangedHandle = Selection->OnChanged().AddSP(this, &SScenoMainWindow::OnSelectionChanged);

	CommandList = MakeShared<FUICommandList>();

	FScenoAppActionSet Actions;
	Actions.NewProject = [this]() { OnNewProject(); };
	Actions.OpenProject = [this]() { OnOpenProject(); };
	Actions.SaveProject = [this]() { OnSaveProject(); };
	Actions.Undo = [this]()
	{
		FString Error;
		const bool bOk = Undo->Undo(Error);
		ReportProjectResult(bOk, Error);
		SetStatusMessage(FText::FromString(FString::Printf(TEXT("Annuler : %s"), *Undo->GetHistorySummary())));
	};
	Actions.Redo = [this]()
	{
		FString Error;
		const bool bOk = Undo->Redo(Error);
		ReportProjectResult(bOk, Error);
		SetStatusMessage(FText::FromString(FString::Printf(TEXT("Retablir : %s"), *Undo->GetHistorySummary())));
	};
	Actions.DeleteSelection = [this]()
	{
		// La suppression des fixtures n'a pas encore de commande metier : E07 livre la
		// selection et son grisage, pas la destruction.
		SetStatusMessage(FText::FromString(FString::Printf(
			TEXT("Suppression a venir (%s)"), *Selection->Describe())));
	};
	Actions.AddFixture = [this]() { SetStatusMessage(LOCTEXT("StatusAddFixture", "Ajouter une fixture : a brancher en E06.")); };
	Actions.ToggleGrid = [this]() { SetStatusMessage(LOCTEXT("StatusGrid", "Grille.")); };
	Actions.ResetLayout = [this]() { OnResetLayout(); };
	Actions.About = [this]() { SetStatusMessage(LOCTEXT("StatusAbout", "ScenoSuite 0.1 - fenetre principale (E04).")); };

	BindScenoAppCommands(CommandList.ToSharedRef(), Actions);

	// Un onglet proprietaire est obligatoire pour un gestionnaire de dock.
	OwnerTab = SNew(SDockTab).TabRole(ETabRole::MajorTab);
	TabManager = FGlobalTabmanager::Get()->NewTabManager(OwnerTab.ToSharedRef());

	for (const FScenoPanelDescriptor& Panel : LayoutManager->GetPanels())
	{
		const FName PanelId = Panel.Id;
		TabManager->RegisterTabSpawner(PanelId,
			FOnSpawnTab::CreateLambda([this, PanelId](const FSpawnTabArgs& Args)
			{
				return SpawnPanelTab(Args, PanelId);
			}))
			.SetDisplayName(Panel.Title)
			.SetAutoGenerateMenuEntry(false);
	}

	// Disposition enregistree si elle existe, sinon la disposition de reference.
	const TSharedRef<FTabManager::FLayout> Layout =
		FLayoutSaveRestore::LoadFromConfig(ScenoLayoutIniFile(), LayoutManager->BuildLayout());

	// La geometrie du dock est persistee par le mecanisme standard de l'editeur.
	TabManager->SetOnPersistLayout(FTabManager::FOnPersistLayout::CreateLambda(
		[](const TSharedRef<FTabManager::FLayout>& InLayout)
		{
			FLayoutSaveRestore::SaveToConfig(ScenoLayoutIniFile(), InLayout);
		}));

	OwnerTab->SetContent(
		SNew(SVerticalBox)

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			MakeMenuBar()
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			MakeToolBar()
		]

		+ SVerticalBox::Slot()
		.FillHeight(1.f)
		[
			TabManager->RestoreFrom(Layout, TSharedPtr<SWindow>()).ToSharedRef()
		]

		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			MakeStatusBar()
		]
	);

	ChildSlot
	[
		OwnerTab.ToSharedRef()
	];

	SetStatusMessage(LOCTEXT("StatusReady", "Pret."));
	UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] fenetre construite : panneaux=%d layout=%s"),
		LayoutManager->GetPanels().Num(), *LayoutManager->SerializePanels());
}

TSharedRef<SWidget> SScenoMainWindow::MakeMenuBar()
{
	FMenuBarBuilder MenuBarBuilder(CommandList.ToSharedRef());
	MenuBarBuilder.AddPullDownMenu(LOCTEXT("MenuFile", "Fichier"), LOCTEXT("MenuFileTip", "Projet"),
		FNewMenuDelegate::CreateSP(this, &SScenoMainWindow::FillFileMenu));
	MenuBarBuilder.AddPullDownMenu(LOCTEXT("MenuEdit", "Edition"), LOCTEXT("MenuEditTip", "Historique et selection"),
		FNewMenuDelegate::CreateSP(this, &SScenoMainWindow::FillEditMenu));
	MenuBarBuilder.AddPullDownMenu(LOCTEXT("MenuScene", "Scene"), LOCTEXT("MenuSceneTip", "Contenu de la scene"),
		FNewMenuDelegate::CreateSP(this, &SScenoMainWindow::FillSceneMenu));
	MenuBarBuilder.AddPullDownMenu(LOCTEXT("MenuView", "Affichage"), LOCTEXT("MenuViewTip", "Panneaux et grille"),
		FNewMenuDelegate::CreateSP(this, &SScenoMainWindow::FillViewMenu));
	MenuBarBuilder.AddPullDownMenu(LOCTEXT("MenuHelp", "Aide"), LOCTEXT("MenuHelpTip", "A propos"),
		FNewMenuDelegate::CreateSP(this, &SScenoMainWindow::FillHelpMenu));

	return MenuBarBuilder.MakeWidget();
}

void SScenoMainWindow::FillFileMenu(FMenuBuilder& Builder)
{
	Builder.AddMenuEntry(FScenoAppCommands::Get().NewProject);
	Builder.AddMenuEntry(FScenoAppCommands::Get().OpenProject);
	Builder.AddMenuEntry(FScenoAppCommands::Get().SaveProject);

	// Recents : meme liste que les commandes console, bornee par le gestionnaire.
	const TArray<FString>& Recent = Projects->GetRecents().Get();
	if (Recent.Num() > 0)
	{
		Builder.AddMenuSeparator();
		for (int32 Index = 0; Index < Recent.Num(); ++Index)
		{
			const FString Path = Recent[Index];
			Builder.AddMenuEntry(
				FText::FromString(FPaths::GetCleanFilename(Path)),
				FText::FromString(Path),
				FSlateIcon(),
				FExecuteAction::CreateLambda([this, Path]() { OpenProjectPath(Path); }));
		}
		Builder.AddMenuSeparator();
		Builder.AddMenuEntry(
			LOCTEXT("CloseProject", "Fermer le projet"),
			LOCTEXT("CloseProjectTip", "Ferme le projet courant sans quitter l'application"),
			FSlateIcon(),
			FExecuteAction::CreateSP(this, &SScenoMainWindow::CloseProject));
	}
}

void SScenoMainWindow::FillEditMenu(FMenuBuilder& Builder)
{
	Builder.AddMenuEntry(FScenoAppCommands::Get().Undo);
	Builder.AddMenuEntry(FScenoAppCommands::Get().Redo);
	Builder.AddMenuSeparator();
	Builder.AddMenuEntry(FScenoAppCommands::Get().DeleteSelection);
}

void SScenoMainWindow::FillSceneMenu(FMenuBuilder& Builder)
{
	Builder.AddMenuEntry(FScenoAppCommands::Get().AddFixture);
	Builder.AddMenuEntry(FScenoAppCommands::Get().ToggleGrid);
}

void SScenoMainWindow::FillViewMenu(FMenuBuilder& Builder)
{
	Builder.AddMenuEntry(FScenoAppCommands::Get().ToggleGrid);
	Builder.AddMenuEntry(FScenoAppCommands::Get().ResetLayout);
}

void SScenoMainWindow::FillHelpMenu(FMenuBuilder& Builder)
{
	Builder.AddMenuEntry(FScenoAppCommands::Get().About);
}

TSharedRef<SWidget> SScenoMainWindow::MakeToolBar()
{
	FToolBarBuilder ToolbarBuilder(CommandList.ToSharedRef(), FMultiBoxCustomization::None);
	ToolbarBuilder.AddToolBarButton(FScenoAppCommands::Get().NewProject);
	ToolbarBuilder.AddToolBarButton(FScenoAppCommands::Get().OpenProject);
	ToolbarBuilder.AddToolBarButton(FScenoAppCommands::Get().SaveProject);
	ToolbarBuilder.AddSeparator();
	ToolbarBuilder.AddToolBarButton(FScenoAppCommands::Get().Undo);
	ToolbarBuilder.AddToolBarButton(FScenoAppCommands::Get().Redo);
	ToolbarBuilder.AddSeparator();
	ToolbarBuilder.AddToolBarButton(FScenoAppCommands::Get().AddFixture);
	ToolbarBuilder.AddToolBarButton(FScenoAppCommands::Get().DeleteSelection);

	return SNew(SBorder)
		.BorderImage(FScenoAppStyle::Get().GetBrush(FScenoAppStyle::ToolbarBackgroundKey))
		.Padding(FMargin(4.f, 2.f))
		[
			ToolbarBuilder.MakeWidget()
		];
}

TSharedRef<SWidget> SScenoMainWindow::MakeStatusBar()
{
	return SNew(SBorder)
		.BorderImage(FScenoAppStyle::Get().GetBrush(FScenoAppStyle::PanelBorderKey))
		.Padding(FMargin(8.f, 3.f))
		[
			SNew(SHorizontalBox)

			+ SHorizontalBox::Slot()
			.FillWidth(1.f)
			.VAlign(VAlign_Center)
			[
				SAssignNew(StatusTextBlock, STextBlock)
				.ColorAndOpacity(FScenoAppStyle::Get().GetColor(FScenoAppStyle::MutedTextColorKey))
			]

			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SThrobber)
				.Visibility_Lambda([this]()
				{
					return StatusModel->IsBusy() ? EVisibility::Visible : EVisibility::Collapsed;
				})
			]
		];
}

TSharedRef<SDockTab> SScenoMainWindow::SpawnPanelTab(const FSpawnTabArgs& Args, FName PanelId)
{
	FText Title = LOCTEXT("PanelUnknown", "Panneau");
	for (const FScenoPanelDescriptor& Panel : LayoutManager->GetPanels())
	{
		if (Panel.Id == PanelId)
		{
			Title = Panel.Title;
			break;
		}
	}

	return SNew(SDockTab)
		.TabRole(ETabRole::PanelTab)
		.Label(Title)
		[
			MakePanelPlaceholder(PanelId)
		];
}

TSharedRef<SWidget> SScenoMainWindow::MakePanelPlaceholder(FName PanelId)
{
	return SNew(SBorder)
		.BorderImage(FScenoAppStyle::Get().GetBrush(FScenoAppStyle::PanelBackgroundKey))
		.Padding(FMargin(12.f))
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.ColorAndOpacity(FScenoAppStyle::Get().GetColor(FScenoAppStyle::TextColorKey))
				.Text(FText::FromName(PanelId))
			]

			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(FMargin(0.f, 6.f))
			[
				SNew(SSeparator)
			]

			+ SVerticalBox::Slot()
			.FillHeight(1.f)
			[
				SNew(STextBlock)
				.ColorAndOpacity(FScenoAppStyle::Get().GetColor(FScenoAppStyle::MutedTextColorKey))
				.AutoWrapText(true)
				.Text(LOCTEXT("PanelPending", "Panneau en attente : le contenu arrive avec l'etape suivante."))
			]
		];
}

void SScenoMainWindow::OnResetLayout()
{
	// Retour a l'ordre de reference, puis persistance immediate.
	FScenoLayoutManager Fresh;
	FString Error;
	LayoutManager->DeserializePanels(Fresh.SerializePanels(), Error);

	if (TabManager.IsValid())
	{
		TabManager->RestoreFrom(LayoutManager->BuildLayout(), TSharedPtr<SWindow>());
	}

	SetStatusMessage(LOCTEXT("StatusResetLayout", "Disposition reinitialisee."));
}

void SScenoMainWindow::SetStatusMessage(const FText& Message)
{
	if (StatusModel.IsValid())
	{
		StatusModel->SetMessage(Message);
	}
	if (StatusTextBlock.IsValid())
	{
		StatusTextBlock->SetText(Message);
	}
	UE_LOG(LogScenoApp, Verbose, TEXT("[ScenoApp] statut : %s"), *Message.ToString());
}

SScenoMainWindow::~SScenoMainWindow()
{
	if (Selection.IsValid())
	{
		Selection->OnChanged().Remove(SelectionChangedHandle);
	}
}

void SScenoMainWindow::OnSelectionChanged(const FScenoSelection& Model)
{
	RefreshAppContext();
	SetStatusMessage(FText::FromString(Model.Describe()));
}

void SScenoMainWindow::SetOwnerWindow(const TSharedPtr<SWindow>& InWindow)
{
	OwnerWindow = InWindow;
	UpdateWindowTitle();
}

void SScenoMainWindow::UpdateWindowTitle()
{
	if (TSharedPtr<SWindow> Window = OwnerWindow.Pin())
	{
		Window->SetTitle(FText::FromString(Projects->GetWindowTitle()));
	}
}

void SScenoMainWindow::RefreshAppContext()
{
	FScenoAppContext Fresh;
	Fresh.bProjectOpen = Projects->IsOpen();
	Fresh.bHasSelection = Selection.IsValid() && !Selection->IsEmpty();
	Fresh.bCanUndo = Undo->CanUndo();
	Fresh.bCanRedo = Undo->CanRedo();
	ScenoAppContext::Set(Fresh);
}

void SScenoMainWindow::ReportProjectResult(bool bOk, const FString& Error)
{
	if (bOk)
	{
		SetStatusMessage(FText::FromString(Projects->GetWindowTitle()));
	}
	else
	{
		SetStatusMessage(FText::FromString(Error.IsEmpty() ? TEXT("Operation impossible.") : Error));
	}
	UpdateWindowTitle();
	RefreshAppContext();
}

void SScenoMainWindow::OnNewProject()
{
	const FString Name = TEXT("Nouveau projet");
	FString Error;
	const bool bOk = Projects->NewProject(Name, FScenoProjectManager::MakeWorkingDatabasePath(Name), Error);
	ReportProjectResult(bOk, Error);
}

void SScenoMainWindow::OnOpenProject()
{
	FString Archive;
	if (!PickArchive(Archive, false))
	{
		SetStatusMessage(LOCTEXT("OpenUnavailable",
			"Aucun dialogue de fichier hors editeur : utiliser Sceno.Project.Open <chemin>."));
		return;
	}
	OpenProjectPath(Archive);
}

void SScenoMainWindow::OpenProjectPath(const FString& ArchivePath)
{
	const FString Name = FScenoProjectManager::ProjectNameFromPath(ArchivePath);
	const FString Assets = FPaths::ProjectSavedDir() / TEXT("ScenoData/Assets") / Name;
	FString Error;
	const bool bOk = Projects->OpenProject(ArchivePath,
		FScenoProjectManager::MakeWorkingDatabasePath(Name), Assets, Error);
	ReportProjectResult(bOk, Error);
}

void SScenoMainWindow::OnSaveProject()
{
	FString Archive = Projects->HasArchive() ? Projects->GetContext().ArchivePath : FString();
	if (Archive.IsEmpty())
	{
		if (!PickArchive(Archive, true))
		{
			SetStatusMessage(LOCTEXT("SaveUnavailable",
				"Aucun dialogue de fichier hors editeur : utiliser Sceno.Project.SaveAs <chemin>."));
			return;
		}
	}

	FString Error;
	const bool bOk = Projects->HasArchive()
		? Projects->SaveProject(Error)
		: Projects->SaveProjectAs(Archive, Error);
	ReportProjectResult(bOk, Error);
}

void SScenoMainWindow::CloseProject()
{
	FString Error;
	Projects->CloseProject(Error);
	ReportProjectResult(true, Error);
}

bool SScenoMainWindow::PickArchive(FString& OutPath, bool bSave)
{
#if WITH_EDITOR
	IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
	if (Desktop == nullptr)
	{
		return false;
	}

	TArray<FString> Picked;
	const uint32 Flags = static_cast<uint32>(EFileDialogFlags::None);

	// Les dialogues s'ouvrent sur le dossier choisi dans les preferences, pas sur le dossier
	// du moteur (E08) : un chemin vide retombe sur le dossier du projet.
	const FString StartDirectory = Settings.IsValid() && !Settings->GetProjectsDirectory().IsEmpty()
		? Settings->GetProjectsDirectory()
		: FPaths::ProjectDir();

	if (bSave)
	{
		if (!Desktop->SaveFileDialog(nullptr, TEXT("Enregistrer le projet ScenoSuite"),
			StartDirectory, TEXT("projet.sceno"), FScenoProjectManager::GetFileDialogFilter(),
			Flags, Picked) || Picked.Num() == 0)
		{
			return false;
		}
		OutPath = Picked[0];
		return true;
	}

	if (!Desktop->OpenFileDialog(nullptr, TEXT("Ouvrir un projet ScenoSuite"), StartDirectory,
		TEXT(""), FScenoProjectManager::GetFileDialogFilter(), Flags, Picked) || Picked.Num() == 0)
	{
		return false;
	}
	OutPath = Picked[0];
	return true;
#else
	return false;
#endif
}

TSharedPtr<SWindow> SScenoMainWindow::OpenWindow(TSharedPtr<FScenoProjectManager> InProjectManager,
	TSharedPtr<FScenoUndoService> InUndoService, TSharedPtr<FScenoSelection> InSelection,
	TSharedPtr<FScenoSettings> InSettings)
{
	TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(LOCTEXT("WindowTitle", "ScenoSuite"))
		.ClientSize(FVector2D(1440.f, 900.f))
		.SupportsMaximize(true)
		.SupportsMinimize(true);

	TSharedRef<SScenoMainWindow> Content = SNew(SScenoMainWindow)
		.ProjectManager(InProjectManager)
		.UndoService(InUndoService)
		.SelectionModel(InSelection)
		.SettingsModel(InSettings);
	Window->SetContent(Content);
	Content->SetOwnerWindow(Window);

	FSlateApplication::Get().AddWindow(Window);

	UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] fenetre ouverte : %s"),
		*FScenoLayoutManager::LayoutName.ToString());
	return Window;
}

#undef LOCTEXT_NAMESPACE
