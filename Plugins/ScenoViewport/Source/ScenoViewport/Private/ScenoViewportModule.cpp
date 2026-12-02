// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Parse.h"
#include "Viewport/SScenoViewport.h"
#include "Widgets/SWindow.h"

namespace
{
	/** Fenetre de demonstration : une seule a la fois, ramenee au premier plan si on la redemande. */
	TSharedPtr<SWindow> GScenoViewportWindow;

	void OpenScenoViewportWindow()
	{
		if (!FSlateApplication::IsInitialized())
		{
			return;
		}

		if (GScenoViewportWindow.IsValid())
		{
			GScenoViewportWindow->BringToFront(true);
			return;
		}

		GScenoViewportWindow = SNew(SWindow)
			.Title(FText::FromString(TEXT("ScenoSuite - Viewport (E17)")))
			.ClientSize(FVector2D(1280.0, 720.0))
			.SizingRule(ESizingRule::UserSized)
			.SupportsMinimize(true)
			.SupportsMaximize(true)
			[
				SNew(SScenoViewport)
			];

		FSlateApplication::Get().AddWindow(GScenoViewportWindow.ToSharedRef());
	}

	void CloseScenoViewportWindow()
	{
		if (GScenoViewportWindow.IsValid())
		{
			GScenoViewportWindow->RequestDestroyWindow();
			GScenoViewportWindow.Reset();
		}
	}
}

/**
 * Module runtime du viewport (E17). Aucune dependance a UnrealEd : le viewport doit exister
 * dans un build de jeu comme dans l'editeur.
 *
 * Deux façons de montrer la fenêtre : la commande `ScenoViewport.Open` (a taper dans la console)
 * et l'option de ligne de commande `-ScenoViewportWindow`, qui l'ouvre au demarrage. C'est ce
 * qui permet de verifier a l'ecran ce que les tests verifient en nombres.
 */
class FScenoViewportModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		OpenCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("ScenoViewport.Open"),
			TEXT("Ouvre la fenetre de viewport ScenoSuite (camera orbitale, grille metrique)."),
			FConsoleCommandDelegate::CreateStatic(&OpenScenoViewportWindow));

		CloseCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("ScenoViewport.Close"),
			TEXT("Ferme la fenetre de viewport ScenoSuite."),
			FConsoleCommandDelegate::CreateStatic(&CloseScenoViewportWindow));

		PostEngineInitHandle = FCoreDelegates::OnPostEngineInit.AddLambda([]()
		{
			if (FParse::Param(FCommandLine::Get(), TEXT("ScenoViewportWindow")))
			{
				OpenScenoViewportWindow();
			}
		});
	}

	virtual void ShutdownModule() override
	{
		CloseScenoViewportWindow();

		if (PostEngineInitHandle.IsValid())
		{
			FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitHandle);
			PostEngineInitHandle.Reset();
		}
		if (OpenCommand != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(OpenCommand);
			OpenCommand = nullptr;
		}
		if (CloseCommand != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(CloseCommand);
			CloseCommand = nullptr;
		}
	}

private:
	IConsoleCommand* OpenCommand = nullptr;
	IConsoleCommand* CloseCommand = nullptr;
	FDelegateHandle PostEngineInitHandle;
};

IMPLEMENT_MODULE(FScenoViewportModule, ScenoViewport)
