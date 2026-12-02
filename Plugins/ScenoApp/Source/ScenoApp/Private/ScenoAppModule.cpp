// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"

#include "Commands/ScenoAppCommands.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Project/ScenoProjectManager.h"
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
		MainWindow = SScenoMainWindow::OpenWindow(ProjectManager);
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
		}
		else
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoApp] %s echoue : %s"), *Operation, *Error);
		}
		OutError = Error;
		RefreshTitle();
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
	TWeakPtr<SWindow> MainWindow;

	/** Commandes declarees dans FScenoAppCommands::RegisterCommands (Fichier, Edition, Scene, Affichage, Aide). */
	static constexpr int32 NumCommands = 10;
};

IMPLEMENT_MODULE(FScenoAppModule, ScenoApp)
