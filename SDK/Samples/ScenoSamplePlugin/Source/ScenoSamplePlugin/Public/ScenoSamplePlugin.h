// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IScenoExtension.h"
#include "Logging/LogMacros.h"

DECLARE_LOG_CATEGORY_EXTERN(LogScenoSamplePlugin, Log, All);

/** Identifiants publics du plugin : stables entre versions. */
namespace ScenoSamplePluginIds
{
	static const FName ExtensionId(TEXT("ScenoSamplePlugin"));
	static const FName GreetingServiceId(TEXT("ScenoSampleGreeting"));
}

/**
 * Service publie dans le FScenoServiceRegistry pendant l'activation.
 * Le registre accepte des objets partages, UObject ou non.
 */
struct FScenoSampleGreetingService
{
	FString Greeting = TEXT("Bonjour depuis ScenoSamplePlugin");

	FString MakeMessage(const FString& Name) const
	{
		return FString::Printf(TEXT("%s, %s !"), *Greeting, *Name);
	}
};

/**
 * Exemple minimal mais complet d'extension Sceno.
 *
 * Cycle de vie : le module enregistre sa fabrique dans StartupModule(), le noyau
 * instancie l'extension, appelle OnActivate() puis OnDeactivate(), et le module
 * retire sa fabrique dans ShutdownModule(). Aucun redemarrage n'est necessaire.
 */
class SCENOSAMPLEPLUGIN_API FScenoSamplePluginExtension : public IScenoExtension
{
public:
	//~ Begin IScenoExtension
	virtual FName GetExtensionId() const override;
	virtual FString GetSemanticVersion() const override;
	virtual TArray<FName> GetDependencies() const override;
	virtual bool OnActivate(FScenoServiceRegistry& Registry) override;
	virtual void OnDeactivate() override;
	//~ End IScenoExtension
};
