// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"

#include "ScenoExtensionFactory.h"
#include "ScenoMarketDemo.h"

class FScenoMarketDemoModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FScenoExtensionFactories::RegisterFactory(ScenoMarketDemoIds::ExtensionId, []
		{
			return MakeShared<FScenoMarketDemoExtension>();
		});
		UE_LOG(LogScenoMarketDemo, Log, TEXT("Module charge depuis le paquet installe."));
	}

	virtual void ShutdownModule() override
	{
		FScenoExtensionFactories::UnregisterFactory(ScenoMarketDemoIds::ExtensionId);
		UE_LOG(LogScenoMarketDemo, Log, TEXT("Module decharge."));
	}

	virtual bool SupportsDynamicReloading() override
	{
		return true;
	}
};

IMPLEMENT_MODULE(FScenoMarketDemoModule, ScenoMarketDemo)
