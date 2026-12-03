// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "ScenoLogs.h"

#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ScenoUI/ScenoWorkspace.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/SWindow.h"

#define LOCTEXT_NAMESPACE "ScenoUI"


namespace
{
	const FName ScenoWorkspaceTabName(TEXT("ScenoWorkspace"));

	/** Derniere fenetre construite : point d'entree des commandes de verification. */
	TWeakPtr<SScenoWorkspace> GWorkspace;

	TSharedRef<SDockTab> SpawnWorkspaceTab(const FSpawnTabArgs& Args)
	{
		UE_LOG(LogScenoApp, Log, TEXT("[ScenoUI] Onglet ScenoSuite construit."));
		const TSharedRef<SScenoWorkspace> Workspace = SNew(SScenoWorkspace);
		GWorkspace = Workspace;
		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				Workspace
			];
	}

	/**
	 * Preuve `-ScenoProofExport` : ouvre la fenetre ScenoSuite sur la section Export et capture
	 * son image une fois Slate calcule. Aucun clic et aucun handle de bureau : la capture passe
	 * par `FSlateApplication::TakeScreenshot`, comme les preuves de menu du viewport.
	 */
	void RunExportProof()
	{
		if (!FSlateApplication::IsInitialized())
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoProofExport] Slate indisponible : preuve ignoree."));
			return;
		}

		const TSharedRef<SScenoWorkspace> Workspace = SNew(SScenoWorkspace);
		// 7 = Export, meme ordre que la barre de sections de la fenetre.
		Workspace->ShowPanel(7);

		TSharedPtr<SWindow> Window = SNew(SWindow)
			.Title(FText::FromString(TEXT("ScenoSuite - Export (preuve -ScenoProofExport)")))
			.ClientSize(FVector2D(1240.0, 820.0))
			.SizingRule(ESizingRule::UserSized)
			[
				Workspace
			];
		FSlateApplication::Get().AddWindow(Window.ToSharedRef());

		const FString Path = FPaths::ConvertRelativePathToFull(
			FPaths::ProjectSavedDir() / TEXT("Screenshots/export-settings.png"));
		const double Start = FPlatformTime::Seconds();
		int32 Frames = 0;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
			[Window, Path, Start, Frames](float) mutable
			{
				++Frames;
				// Quelques images pour que la mise en page de la ligne de reglages soit calculee.
				if (Frames < 20 && FPlatformTime::Seconds() - Start < 20.0)
				{
					return true;
				}

				TArray<FColor> Colors;
				FIntVector Size;
				bool bSaved = false;
				if (FSlateApplication::Get().TakeScreenshot(Window->GetContent(), Colors, Size)
					&& Size.X > 0 && Size.Y > 0)
				{
					TArray64<uint8> Png;
					FImageUtils::PNGCompressImageArray(Size.X, Size.Y,
						TArrayView64<const FColor>(Colors.GetData(), Colors.Num()), Png);
					IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
					bSaved = FFileHelper::SaveArrayToFile(Png, *Path);
					UE_LOG(LogScenoApp, Display, TEXT("[ScenoProofExport] %dx%d %s"),
						Size.X, Size.Y, bSaved ? *Path : TEXT("ECHEC"));
				}
				else
				{
					UE_LOG(LogScenoApp, Warning, TEXT("[ScenoProofExport] capture impossible."));
				}

				GLog->Flush();
				FPlatformMisc::RequestExit(false);
				return false;
			}), 0.0f);
	}

	/** Depose une fixture dans la fenetre ouverte : meme chemin que le glisser-deposer de la palette. */
	void DropFixtureFromConsole(const TArray<FString>& Args)
	{
		if (!GWorkspace.IsValid())
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoUI] Depot demande sans fenetre ouverte."));
			return;
		}
		GWorkspace.Pin()->DropFixture(Args.Num() > 0 ? Args[0] : TEXT("moving-head"));
	}
}

void SScenoWorkspace::OpenTab()
{
	const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->TryInvokeTab(ScenoWorkspaceTabName);
	UE_LOG(LogScenoApp, Log, TEXT("[ScenoUI] Ouverture demandee : onglet=%s."),
		Tab.IsValid() ? TEXT("cree") : TEXT("indisponible"));
}

class FScenoUIModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
			ScenoWorkspaceTabName,
			FOnSpawnTab::CreateStatic(&SpawnWorkspaceTab))
			.SetDisplayName(LOCTEXT("TabTitle", "ScenoSuite"))
			.SetTooltipText(LOCTEXT("TabTooltip", "Photometrie, layout, rigging, fixtures, cablage, validation et export"))
			.SetMenuType(ETabSpawnerMenuType::Hidden);

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateLambda([]
		{
			FToolMenuOwnerScoped OwnerScoped(FName(TEXT("ScenoUI")));
			UToolMenu* ToolsMenu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
			if (ToolsMenu == nullptr)
			{
				return;
			}
			FToolMenuSection& Section = ToolsMenu->FindOrAddSection(TEXT("ScenoSuite"));
			Section.AddMenuEntry(
				TEXT("Sceno.OpenWorkspace"),
				LOCTEXT("OpenWorkspace", "Ouvrir ScenoSuite"),
				LOCTEXT("OpenWorkspaceTooltip", "Fenetre unifiee ScenoSuite"),
				FSlateIcon(),
				FUIAction(FExecuteAction::CreateStatic(&SScenoWorkspace::OpenTab)));
		}));

		OpenCommand = MakeUnique<FAutoConsoleCommand>(
			TEXT("Sceno.OpenUI"),
			TEXT("Ouvre la fenetre ScenoSuite."),
			FConsoleCommandDelegate::CreateStatic(&SScenoWorkspace::OpenTab));

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoProofExport")))
		{
			RunExportProof();
		}

		DropCommand = IConsoleManager::Get().RegisterConsoleCommand(
			TEXT("Sceno.UI.DropFixture"),
			TEXT("Depose une fixture dans la fenetre ScenoSuite ouverte : Sceno.UI.DropFixture <type>."),
			FConsoleCommandWithArgsDelegate::CreateStatic(&DropFixtureFromConsole));
	}

	virtual void ShutdownModule() override
	{
		if (DropCommand != nullptr)
		{
			IConsoleManager::Get().UnregisterConsoleObject(DropCommand);
			DropCommand = nullptr;
		}
		OpenCommand.Reset();
		GWorkspace.Reset();
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(ScenoWorkspaceTabName);
	}

private:
	TUniquePtr<FAutoConsoleCommand> OpenCommand;
	IConsoleObject* DropCommand = nullptr;
};

IMPLEMENT_MODULE(FScenoUIModule, ScenoUI)

#undef LOCTEXT_NAMESPACE
