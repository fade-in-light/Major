// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

#include "Framework/Docking/TabManager.h"
#include "HAL/IConsoleManager.h"
#include "ScenoUI/ScenoWorkspace.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "ScenoUI"

DEFINE_LOG_CATEGORY_STATIC(LogScenoUI, Log, All);

namespace
{
	const FName ScenoWorkspaceTabName(TEXT("ScenoWorkspace"));

	/** Derniere fenetre construite : point d'entree des commandes de verification. */
	TWeakPtr<SScenoWorkspace> GWorkspace;

	TSharedRef<SDockTab> SpawnWorkspaceTab(const FSpawnTabArgs& Args)
	{
		UE_LOG(LogScenoUI, Log, TEXT("[ScenoUI] Onglet ScenoSuite construit."));
		const TSharedRef<SScenoWorkspace> Workspace = SNew(SScenoWorkspace);
		GWorkspace = Workspace;
		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				Workspace
			];
	}

	/** Depose une fixture dans la fenetre ouverte : meme chemin que le glisser-deposer de la palette. */
	void DropFixtureFromConsole(const TArray<FString>& Args)
	{
		if (!GWorkspace.IsValid())
		{
			UE_LOG(LogScenoUI, Warning, TEXT("[ScenoUI] Depot demande sans fenetre ouverte."));
			return;
		}
		GWorkspace.Pin()->DropFixture(Args.Num() > 0 ? Args[0] : TEXT("moving-head"));
	}
}

void SScenoWorkspace::OpenTab()
{
	const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->TryInvokeTab(ScenoWorkspaceTabName);
	UE_LOG(LogScenoUI, Log, TEXT("[ScenoUI] Ouverture demandee : onglet=%s."),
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
			.SetTooltipText(LOCTEXT("TabTooltip", "Photometrie, layout, rigging, fixtures et Marketplace"))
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
