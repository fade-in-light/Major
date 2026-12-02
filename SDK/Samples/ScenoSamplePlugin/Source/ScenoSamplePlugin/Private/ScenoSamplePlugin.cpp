// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoSamplePlugin.h"

#include "FScenoServiceRegistry.h"

DEFINE_LOG_CATEGORY(LogScenoSamplePlugin);

FName FScenoSamplePluginExtension::GetExtensionId() const
{
	return ScenoSamplePluginIds::ExtensionId;
}

FString FScenoSamplePluginExtension::GetSemanticVersion() const
{
	return TEXT("1.0.0");
}

TArray<FName> FScenoSamplePluginExtension::GetDependencies() const
{
	return TArray<FName>();
}

bool FScenoSamplePluginExtension::OnActivate(FScenoServiceRegistry& Registry)
{
	TSharedRef<FScenoSampleGreetingService> Service = MakeShared<FScenoSampleGreetingService>();

	if (!Registry.RegisterService(ScenoSamplePluginIds::GreetingServiceId, Service))
	{
		UE_LOG(LogScenoSamplePlugin, Error,
			TEXT("Service '%s' deja enregistre : activation refusee."),
			*ScenoSamplePluginIds::GreetingServiceId.ToString());
		return false;
	}

	UE_LOG(LogScenoSamplePlugin, Log, TEXT("Extension active : %s"),
		*Service->MakeMessage(TEXT("Sceno")));
	return true;
}

void FScenoSamplePluginExtension::OnDeactivate()
{
	// Le noyau retire automatiquement les services enregistres par l'extension.
	UE_LOG(LogScenoSamplePlugin, Log, TEXT("Extension desactivee."));
}
