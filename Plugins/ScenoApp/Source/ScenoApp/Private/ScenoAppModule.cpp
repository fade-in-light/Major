// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"

#include "Commands/ScenoAppCommands.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleManager.h"
#include "ScenoLogs.h"
#include "Style/ScenoAppStyle.h"
#include "Widgets/SScenoMainWindow.h"
#include "Widgets/SWindow.h"

/**
 * Module de la fenetre principale (E04).
 *
 * Il enregistre les commandes, le style, puis ouvre la fenetre a la demande
 * (`Sceno.App.Open`). Aucune fenetre n'est creee au demarrage : un editeur qui
 * charge tous les plugins ne doit pas ouvrir de fenetre intempestive.
 */
class FScenoAppModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FScenoAppCommands::Register();
		FScenoAppStyle::Initialize();

		OpenCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("Sceno.App.Open"),
			TEXT("Ouvre la fenetre principale ScenoSuite."),
			FConsoleCommandDelegate::CreateRaw(this, &FScenoAppModule::OpenMainWindow));

		UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] module demarre : commandes=%d panneaux=%d"),
			NumCommands, FScenoLayoutManager::CanonicalPanelOrder().Num());
	}

	virtual void ShutdownModule() override
	{
		if (OpenCommand != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(OpenCommand);
			OpenCommand = nullptr;
		}

		if (TSharedPtr<SWindow> Window = MainWindow.Pin())
		{
			Window->RequestDestroyWindow();
		}
		MainWindow.Reset();

		FScenoAppStyle::Shutdown();
		FScenoAppCommands::Unregister();

		UE_LOG(LogScenoApp, Display, TEXT("[ScenoApp] module arrete"));
	}

private:
	void OpenMainWindow()
	{
		if (TSharedPtr<SWindow> Existing = MainWindow.Pin())
		{
			Existing->BringToFront(true);
			return;
		}
		MainWindow = SScenoMainWindow::OpenWindow();
	}

	IConsoleCommand* OpenCommand = nullptr;
	TWeakPtr<SWindow> MainWindow;

	/** Commandes declarees dans FScenoAppCommands::RegisterCommands (Fichier, Edition, Scene, Affichage, Aide). */
	static constexpr int32 NumCommands = 10;
};

IMPLEMENT_MODULE(FScenoAppModule, ScenoApp)
