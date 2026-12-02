// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

#include "ScenoExtensionFactory.h"
#include "ScenoSamplePlugin.h"

/**
 * Enregistre la fabrique au chargement du module et la retire au dechargement.
 * C'est ce contrat qui permet a Sceno d'installer puis d'activer le plugin sans
 * redemarrage : le module est charge a chaud, la fabrique devient disponible.
 */
class FScenoSamplePluginModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FScenoExtensionFactories::RegisterFactory(ScenoSamplePluginIds::ExtensionId, []
		{
			return MakeShared<FScenoSamplePluginExtension>();
		});

		UE_LOG(LogScenoSamplePlugin, Log, TEXT("Module charge."));
	}

	virtual void ShutdownModule() override
	{
		FScenoExtensionFactories::UnregisterFactory(ScenoSamplePluginIds::ExtensionId);
		UE_LOG(LogScenoSamplePlugin, Log, TEXT("Module decharge."));
	}

	virtual bool SupportsDynamicReloading() override
	{
		return true;
	}
};

IMPLEMENT_MODULE(FScenoSamplePluginModule, ScenoSamplePlugin)
