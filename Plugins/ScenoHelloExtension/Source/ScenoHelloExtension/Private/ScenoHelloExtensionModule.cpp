// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

#include "ScenoExtensionFactory.h"
#include "ScenoHelloExtension.h"

/**
 * Module du plugin de demonstration.
 *
 * Il enregistre sa fabrique des le chargement du code et la retire avant dechargement :
 * le noyau peut ainsi instancier l'extension autant de fois que necessaire, y compris
 * apres un dechargement/rechargement a chaud.
 */
class FScenoHelloExtensionModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FScenoExtensionFactories::RegisterFactory(ScenoHelloExtensionIds::ExtensionId, []
		{
			return MakeShared<FScenoHelloExtension>();
		});

		UE_LOG(LogScenoHelloExtension, Log, TEXT("[ScenoHelloExtension] Module charge."));
	}

	virtual void ShutdownModule() override
	{
		FScenoExtensionFactories::UnregisterFactory(ScenoHelloExtensionIds::ExtensionId);

		UE_LOG(LogScenoHelloExtension, Log, TEXT("[ScenoHelloExtension] Module decharge."));
	}

	virtual bool SupportsDynamicReloading() override
	{
		return true;
	}

	virtual bool IsGameModule() const override
	{
		return false;
	}
};

IMPLEMENT_MODULE(FScenoHelloExtensionModule, ScenoHelloExtension)
