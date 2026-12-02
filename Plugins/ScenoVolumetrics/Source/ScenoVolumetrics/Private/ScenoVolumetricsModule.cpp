// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "Logging/LogMacros.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoVolumetrics, Log, All);

/** Defini dans ScenoVolumetricsEditor.cpp (no-op hors editeur). */
void ScenoVolumetrics_EnsureEditorAssets();

class FScenoVolumetricsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		ScenoVolumetrics_EnsureEditorAssets();

		UE_LOG(LogScenoVolumetrics, Log,
			TEXT("[ScenoVolumetrics] Haze volumetrique pret (Lumen GI + Reflections)."));
	}

	virtual void ShutdownModule() override
	{
		UE_LOG(LogScenoVolumetrics, Log, TEXT("[ScenoVolumetrics] Arret."));
	}
};

IMPLEMENT_MODULE(FScenoVolumetricsModule, ScenoVolumetrics)
