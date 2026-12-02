// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

#include "BlankPlugin.h"
#include "ScenoExtensionFactory.h"

class FBlankPluginModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FScenoExtensionFactories::RegisterFactory(BlankPluginIds::ExtensionId, []
		{
			return MakeShared<FBlankPluginExtension>();
		});
	}

	virtual void ShutdownModule() override
	{
		FScenoExtensionFactories::UnregisterFactory(BlankPluginIds::ExtensionId);
	}

	virtual bool SupportsDynamicReloading() override
	{
		return true;
	}
};

IMPLEMENT_MODULE(FBlankPluginModule, BlankPlugin)
