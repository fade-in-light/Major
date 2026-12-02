// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "Logging/LogMacros.h"
#include "Interfaces/IPluginManager.h"
#include "ShaderCore.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoRender, Log, All);

class FScenoRenderModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		// Mappe /Plugin/ScenoRender -> <Plugin>/Shaders pour les includes .usf.
		if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ScenoRender")))
		{
			const FString ShaderDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Shaders"));
			AddShaderSourceDirectoryMapping(TEXT("/Plugin/ScenoRender"), ShaderDir);
		}

		UE_LOG(LogScenoRender, Log, TEXT("[ScenoRender] API shaders initialisee (v1)."));
	}

	virtual void ShutdownModule() override
	{
		UE_LOG(LogScenoRender, Log, TEXT("[ScenoRender] API shaders arretee."));
	}
};

IMPLEMENT_MODULE(FScenoRenderModule, ScenoRender)
