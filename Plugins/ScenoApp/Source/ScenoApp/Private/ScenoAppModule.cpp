// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"

#include "Commands/ScenoAppCommands.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Binding/ScenoSelection.h"
#include "ScenoSettings.h"
#include "Project/ScenoProjectManager.h"
#include "Project/ScenoUndoService.h"
#include "ScenoViewportBridge.h"
#include "ScenoLogs.h"
#include "Style/ScenoAppStyle.h"
#include "Widgets/SScenoMainWindow.h"
#include "Widgets/SWindow.h"

/**
 * Module de la fenetre principale (E04) et des projets (E05).
 *
 * Un seul `FScenoProjectManager` est partage par la fenetre et par les commandes
 * console : ouvrir un projet en console met a jour le titre de la fenetre ouverte,
 * et l'inverse. Aucune fenetre n'est creee au demarrage.
 *
 * Les commandes `Sceno.Project.*` existent parce que les dialogues de fichiers
 * viennent d'un module de developpement : sans elles, l'application packagee
 * n'aurait aucun moyen d'ouvrir ou d'enregistrer un projet.
 */
class FScenoAppModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FScenoAppCommands::Register();
		FScenoAppStyle::Initialize();

		ProjectManager = MakeShared<FScenoProjectManager>();
		UndoService = MakeShared<FScenoUndoService>();
		Selection = MakeShared<FScenoSelection>();
		Settings = MakeShared<FScenoSettings>();
		Settings->Load();

		OpenCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("Sceno.App.Open"),
			TEXT("Ouvre la fenetre principale ScenoSuite."),
			FConsoleCommandDelegate::CreateRaw(this, &FScenoAppModule::OpenMainWindow));

		RegisterProjectCommand(TEXT("Sceno.Project.New"),
			TEXT("Cree un projet vierge : Sceno.Project.New [nom]."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::NewProject));
		RegisterProjectCommand(TEXT("Sceno.Project.Open"),
			TEXT("Ouvre une archive .sceno : Sceno.Project.Open <chemin>."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::OpenProject));
		RegisterProjectCommand(TEXT("Sceno.Project.Save"),
			TEXT("Enregistre le projet courant dans son archive."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SaveProject));
		RegisterProjectCommand(TEXT("Sceno.Project.SaveAs"),
			TEXT("Enregistre le projet courant sous un nouveau chemin : Sceno.Project.SaveAs <chemin>."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SaveProjectAs));
		RegisterProjectCommand(TEXT("Sceno.Project.Recents"),
			TEXT("Liste les projets recents."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::ListRecents));

		RegisterProjectCommand(TEXT("Sceno.Edit.Undo"),
			TEXT("Annule la derniere action du projet courant."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::UndoCommand));
		RegisterProjectCommand(TEXT("Sceno.Edit.Redo"),
			TEXT("Retablit la derniere action annulee."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::RedoCommand));
		RegisterProjectCommand(TEXT("Sceno.Edit.History"),
			TEXT("Affiche l'etat de l'historique undo/redo."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::HistoryCommand));

		RegisterProjectCommand(TEXT("Sceno.Selection.Set"),
			TEXT("Selectionne une seule entite : Sceno.Selection.Set <id>."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SelectionSet));
		RegisterProjectCommand(TEXT("Sceno.Selection.Add"),
			TEXT("Ajoute une entite a la selection : Sceno.Selection.Add <id>."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SelectionAdd));
		RegisterProjectCommand(TEXT("Sceno.Selection.Toggle"),
			TEXT("Bascule une entite dans la selection : Sceno.Selection.Toggle <id>."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SelectionToggle));
		RegisterProjectCommand(TEXT("Sceno.Selection.Clear"),
			TEXT("Vide la selection."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SelectionClear));
		RegisterProjectCommand(TEXT("Sceno.Selection.Show"),
			TEXT("Affiche la selection courante et son focus."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SelectionShow));

		RegisterProjectCommand(TEXT("Sceno.Settings.Show"),
			TEXT("Affiche les preferences applicatives et leur fichier."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SettingsShow));
		RegisterProjectCommand(TEXT("Sceno.Settings.Set"),
			TEXT("Sceno.Settings.Set <cle> <valeur> : projects, gdtf, captures, exports, language, units, quality, autosave, autosaveMinutes."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SettingsSet));
		RegisterProjectCommand(TEXT("Sceno.Settings.Reset"),
			TEXT("Remet les preferences par defaut et les enregistre."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SettingsReset));
		RegisterProjectCommand(TEXT("Sceno.Settings.Save"),
			TEXT("Enregistre les preferences courantes."),
			FConsoleCommandWithArgsDelegate::CreateRaw(this, &FScenoAppModule::SettingsSave));

		UE_LOG(LogScenoApp, Display,
			TEXT("[ScenoApp] module demarre : commandes=%d panneaux=%d commandes_projet=%d"),
			NumCommands, FScenoLayoutManager::CanonicalPanelOrder().Num(), ProjectCommands.Num());
	}

	virtual void ShutdownModule() override
	{
		if (OpenCommand != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(OpenCommand);
			OpenCommand = nullptr;
		}

		for (IConsoleObject* Command : ProjectCommands)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Command);
		}
		ProjectCommands.Reset();

		if (TSharedPtr<SWindow> Window = MainWindow.Pin())
		{
			Window->RequestDestroyWindow();
		}
		MainWindow.Reset();

		if (Selection.IsValid())
		{
			Selection->Clear();
			Selection.Reset();
		}

		if (UndoService.IsValid())
		{
			UndoService->Detach();
			UndoService.Reset();
		}

		if (ProjectManager.IsValid())
		{
			FString Error;
			ProjectManager->CloseProject(Error);
			ProjectManager.Reset();
		}

		FScenoAppStyle::Shutdown();
		FScenoAppCommands::Unregister();

		UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] module arrete"));
	}

	/** Fenetre ouverte, s'il y en a une : utilisee par les commandes projet. */
	TWeakPtr<SWindow> GetMainWindow() const { return MainWindow; }

private:
	void RegisterProjectCommand(const TCHAR* Name, const TCHAR* Help,
		const FConsoleCommandWithArgsDelegate& Delegate)
	{
		ProjectCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(Name, Help, Delegate));
	}

	void OpenMainWindow()
	{
		if (TSharedPtr<SWindow> Existing = MainWindow.Pin())
		{
			Existing->BringToFront(true);
			return;
		}
		MainWindow = SScenoMainWindow::OpenWindow(ProjectManager, UndoService, Selection, Settings);
	}

	/** Chemins de session d'un projet : base de travail et dossier d'assets. */
	static void SessionPaths(const FString& ProjectName, FString& OutDatabase, FString& OutAssets)
	{
		OutDatabase = FScenoProjectManager::MakeWorkingDatabasePath(ProjectName);
		OutAssets = FPaths::ProjectSavedDir() / TEXT("ScenoData/Assets") / ProjectName;
	}

	void Report(const FString& Operation, bool bOk, const FString& Error, FString& OutError)
	{
		if (bOk)
		{
			UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] %s : %s"), *Operation, *ProjectManager->GetWindowTitle());

			// Pousse le projet courant dans le viewport ouvert (s'il y en a un).
			if (ProjectManager->IsOpen())
			{
				FScenoChangeBus* Bus = UndoService.IsValid() && UndoService->IsAttached()
					? &UndoService->GetBus() : nullptr;
				ScenoViewportBridge::ConnectToProject(
					ProjectManager->GetDatabase(),
					ProjectManager->GetProject().Id,
					Bus);
			}
			else
			{
				ScenoViewportBridge::DisconnectFromProject();
			}
		}
		else
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoApp] %s echoue : %s"), *Operation, *Error);
		}
		OutError = Error;
		SyncUndo();
		RefreshTitle();
	}

	/** L'historique suit le projet : branche a l'ouverture, coupe a la fermeture. */
	void SyncUndo()
	{
		if (!UndoService.IsValid() || !ProjectManager.IsValid())
		{
			return;
		}

		if (ProjectManager->IsOpen())
		{
			if (!UndoService->IsAttached())
			{
				UndoService->Attach(ProjectManager->GetDatabase());
			}
		}
		else
		{
			UndoService->Detach();
		}

		// La selection appartient au projet : elle ne survit ni a une fermeture ni a un
		// changement de projet (les identifiants d'une autre base n'ont aucun sens ici).
		if (!ProjectManager->IsOpen() && Selection.IsValid())
		{
			Selection->Clear();
		}
	}

	void UndoCommand(const TArray<FString>& Args)
	{
		FString Error;
		const bool bOk = UndoService->Undo(Error);
		if (bOk)
		{
			UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] Sceno.Edit.Undo : %s"),
				*UndoService->GetHistorySummary());
		}
		else
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoApp] Sceno.Edit.Undo echoue : %s"), *Error);
		}
		RefreshTitle();
	}

	void RedoCommand(const TArray<FString>& Args)
	{
		FString Error;
		const bool bOk = UndoService->Redo(Error);
		if (bOk)
		{
			UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] Sceno.Edit.Redo : %s"),
				*UndoService->GetHistorySummary());
		}
		else
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoApp] Sceno.Edit.Redo echoue : %s"), *Error);
		}
		RefreshTitle();
	}

	void HistoryCommand(const TArray<FString>& Args)
	{
		UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] historique : %s branche=%d"),
			*UndoService->GetHistorySummary(), UndoService->IsAttached() ? 1 : 0);
	}

	void LogSelection() const
	{
		UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] %s"), *Selection->Describe());
	}

	void SelectionSet(const TArray<FString>& Args)
	{
		if (Args.Num() >= 1)
		{
			Selection->Select(Args[0]);
		}
		LogSelection();
	}

	void SelectionAdd(const TArray<FString>& Args)
	{
		if (Args.Num() >= 1)
		{
			Selection->Add(Args[0]);
		}
		LogSelection();
	}

	void SelectionToggle(const TArray<FString>& Args)
	{
		if (Args.Num() >= 1)
		{
			Selection->Toggle(Args[0]);
		}
		LogSelection();
	}

	void SelectionClear(const TArray<FString>& Args)
	{
		Selection->Clear();
		LogSelection();
	}

	void SelectionShow(const TArray<FString>& Args) const
	{
		LogSelection();
	}

	void SettingsShow(const TArray<FString>& Args) const
	{
		UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] reglages (%s) : %s"),
			*FScenoSettings::GetDefaultFilePath(), *Settings->Describe());
	}

	void SettingsSet(const TArray<FString>& Args)
	{
		if (Args.Num() < 2)
		{
			UE_LOG(LogScenoApp, Warning, TEXT(
				"[ScenoApp] usage : Sceno.Settings.Set <cle> <valeur> (projects gdtf captures exports language units quality autosave autosaveMinutes)"));
			return;
		}

		FString Value;
		for (int32 Index = 1; Index < Args.Num(); ++Index)
		{
			if (Index > 1)
			{
				Value += TEXT(" ");
			}
			Value += Args[Index];
		}

		const FString Key = Args[0].ToLower();
		FString Error;
		bool bOk = true;

		if (Key == TEXT("projects"))
		{
			bOk = Settings->SetProjectsDirectory(Value, Error);
		}
		else if (Key == TEXT("gdtf"))
		{
			bOk = Settings->SetGdtfLibraryDirectory(Value, Error);
		}
		else if (Key == TEXT("captures"))
		{
			bOk = Settings->SetCapturesDirectory(Value, Error);
		}
		else if (Key == TEXT("exports"))
		{
			bOk = Settings->SetExportsDirectory(Value, Error);
		}
		else if (Key == TEXT("language"))
		{
			EScenoLanguage Parsed;
			bOk = FScenoSettings::TryParseLanguage(Value, Parsed);
			if (bOk)
			{
				Settings->SetLanguage(Parsed);
			}
			else
			{
				Error = TEXT("langue inconnue (fr|en)");
			}
		}
		else if (Key == TEXT("units"))
		{
			EScenoDisplayUnit Parsed;
			bOk = FScenoSettings::TryParseUnit(Value, Parsed);
			if (bOk)
			{
				Settings->SetDisplayUnit(Parsed);
			}
			else
			{
				Error = TEXT("unite inconnue (m|cm|ft)");
			}
		}
		else if (Key == TEXT("quality"))
		{
			EScenoRenderQuality Parsed;
			bOk = FScenoSettings::TryParseQuality(Value, Parsed);
			if (bOk)
			{
				Settings->SetRenderQuality(Parsed);
			}
			else
			{
				Error = TEXT("qualite inconnue (low|medium|high|ultra)");
			}
		}
		else if (Key == TEXT("autosave"))
		{
			Settings->SetAutoSaveEnabled(Value.ToBool());
		}
		else if (Key == TEXT("autosaveminutes"))
		{
			bOk = Settings->SetAutoSaveMinutes(FCString::Atoi(*Value), Error);
		}
		else
		{
			bOk = false;
			Error = FString::Printf(TEXT("cle inconnue : %s"), *Key);
		}

		if (!bOk)
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoApp] reglage refuse : %s"), *Error);
			return;
		}

		Settings->Save();
		UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] reglages : %s"), *Settings->Describe());
	}

	void SettingsReset(const TArray<FString>& Args)
	{
		Settings->ResetToDefaults();
		Settings->Save();
		UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] reglages remis par defaut : %s"), *Settings->Describe());
	}

	void SettingsSave(const TArray<FString>& Args)
	{
		if (Settings->Save())
		{
			UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] reglages enregistres : %s"),
				*FScenoSettings::GetDefaultFilePath());
		}
		else
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoApp] enregistrement des reglages impossible : %s"),
				*FScenoSettings::GetDefaultFilePath());
		}
	}

	void RefreshTitle()
	{
		if (TSharedPtr<SWindow> Window = MainWindow.Pin())
		{
			Window->SetTitle(FText::FromString(ProjectManager->GetWindowTitle()));
		}
	}

	void NewProject(const TArray<FString>& Args)
	{
		const FString Name = Args.Num() > 0 ? FString::Join(Args, TEXT(" ")) : TEXT("Nouveau projet");
		FString Database;
		FString Assets;
		SessionPaths(Name, Database, Assets);

		FString Error;
		const bool bOk = ProjectManager->NewProject(Name, Database, Error);
		Report(TEXT("Sceno.Project.New"), bOk, Error, Error);
	}

	void OpenProject(const TArray<FString>& Args)
	{
		if (Args.Num() == 0)
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoApp] Sceno.Project.Open attend un chemin."));
			return;
		}

		// Un chemin avec espaces arrive decoupe : on recolle les arguments.
		const FString Archive = FString::Join(Args, TEXT(" "));
		const FString Name = FScenoProjectManager::ProjectNameFromPath(Archive);
		FString Database;
		FString Assets;
		SessionPaths(Name, Database, Assets);

		FString Error;
		const bool bOk = ProjectManager->OpenProject(Archive, Database, Assets, Error);
		Report(TEXT("Sceno.Project.Open"), bOk, Error, Error);
	}

	void SaveProject(const TArray<FString>& Args)
	{
		FString Error;
		const bool bOk = ProjectManager->SaveProject(Error);
		Report(TEXT("Sceno.Project.Save"), bOk, Error, Error);
	}

	void SaveProjectAs(const TArray<FString>& Args)
	{
		if (Args.Num() == 0)
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoApp] Sceno.Project.SaveAs attend un chemin."));
			return;
		}

		const FString Archive = FString::Join(Args, TEXT(" "));
		FString Error;
		const bool bOk = ProjectManager->SaveProjectAs(Archive, Error);
		Report(TEXT("Sceno.Project.SaveAs"), bOk, Error, Error);
	}

	void ListRecents(const TArray<FString>& Args)
	{
		const TArray<FString>& Recents = ProjectManager->GetRecents().Get();
		UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] recents : %d"), Recents.Num());
		for (int32 Index = 0; Index < Recents.Num(); ++Index)
		{
			UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] recent %d : %s"), Index, *Recents[Index]);
		}
	}

	IConsoleCommand* OpenCommand = nullptr;
	TArray<IConsoleObject*> ProjectCommands;
	TSharedPtr<FScenoProjectManager> ProjectManager;
	TSharedPtr<FScenoUndoService> UndoService;
	TSharedPtr<FScenoSelection> Selection;
	TSharedPtr<FScenoSettings> Settings;
	TWeakPtr<SWindow> MainWindow;

	/** Commandes declarees dans FScenoAppCommands::RegisterCommands (Fichier, Edition, Scene, Affichage, Aide). */
	static constexpr int32 NumCommands = 10;
};

IMPLEMENT_MODULE(FScenoAppModule, ScenoApp)
