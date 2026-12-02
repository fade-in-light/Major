// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoHelloExtension.h"

#include "FScenoServiceRegistry.h"

DEFINE_LOG_CATEGORY(LogScenoHelloExtension);

FName FScenoHelloExtension::GetExtensionId() const
{
	return ScenoHelloExtensionIds::ExtensionId;
}

FString FScenoHelloExtension::GetSemanticVersion() const
{
	return TEXT("1.0.0");
}

TArray<FName> FScenoHelloExtension::GetDependencies() const
{
	// Aucune dependance : l'extension peut etre chargee seule.
	return TArray<FName>();
}

bool FScenoHelloExtension::OnActivate(FScenoServiceRegistry& Registry)
{
	UE_LOG(LogScenoHelloExtension, Log,
		TEXT("[ScenoHelloExtension] Activation (v%s) : enregistrement du service '%s'."),
		*GetSemanticVersion(), *ScenoHelloExtensionIds::HelloServiceId.ToString());

	TSharedRef<FScenoHelloService> Service = MakeShared<FScenoHelloService>();
	Service->Greeting = TEXT("Bonjour depuis ScenoHelloExtension");

	if (!Registry.RegisterService(ScenoHelloExtensionIds::HelloServiceId, Service))
	{
		UE_LOG(LogScenoHelloExtension, Error,
			TEXT("[ScenoHelloExtension] Le service '%s' est deja enregistre : activation refusee."),
			*ScenoHelloExtensionIds::HelloServiceId.ToString());
		return false;
	}

	UE_LOG(LogScenoHelloExtension, Log, TEXT("[ScenoHelloExtension] Extension active."));
	return true;
}

void FScenoHelloExtension::OnDeactivate()
{
	UE_LOG(LogScenoHelloExtension, Log,
		TEXT("[ScenoHelloExtension] Desactivation : le noyau retire les services de l'extension."));
}
