// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

#include "FScenoExtensionManager.h"
#include "Misc/CoreDelegates.h"
#include "ScenoCoreLog.h"
#include "ScenoLogs.h"

// Une seule definition par catégorie dans tout le projet (etape E03).
DEFINE_LOG_CATEGORY(LogScenoCore);
DEFINE_LOG_CATEGORY(LogScenoScene);
DEFINE_LOG_CATEGORY(LogScenoPatch);
DEFINE_LOG_CATEGORY(LogScenoRender);
DEFINE_LOG_CATEGORY(LogScenoImport);
DEFINE_LOG_CATEGORY(LogScenoApp);

/**
 * Module du noyau Sceno.
 *
 * L'initialisation est differee a OnPostEngineInit : a cet instant, le Plugin Manager a
 * fini de decouvrir et de monter les plugins, ce qui permet de (re)monter un module tiers
 * a chaud sans redemarrer l'editeur.
 */
class FScenoCoreModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		PostEngineInitHandle = FCoreDelegates::OnPostEngineInit.AddRaw(this, &FScenoCoreModule::HandlePostEngineInit);
	}

	virtual void ShutdownModule() override
	{
		if (PostEngineInitHandle.IsValid())
		{
			FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitHandle);
			PostEngineInitHandle.Reset();
		}

		FScenoExtensionManager::Get().Shutdown();
	}

	virtual bool IsGameModule() const override
	{
		return false;
	}

private:
	void HandlePostEngineInit()
	{
		FScenoExtensionManager& Manager = FScenoExtensionManager::Get();

		FString Error;
		if (!Manager.Initialize(&Error))
		{
			UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Initialisation du noyau impossible : %s"), *Error);
			return;
		}

		Manager.ActivateAll();
	}

	FDelegateHandle PostEngineInitHandle;
};

IMPLEMENT_MODULE(FScenoCoreModule, ScenoCore)
