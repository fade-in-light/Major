// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IScenoExtension.h"
#include "Logging/LogMacros.h"

DECLARE_LOG_CATEGORY_EXTERN(LogScenoHelloExtension, Log, All);

/** Identifiant du service publie par l'extension de demonstration. */
namespace ScenoHelloExtensionIds
{
	static const FName ExtensionId(TEXT("ScenoHelloExtension"));
	static const FName HelloServiceId(TEXT("ScenoHelloService"));
}

/**
 * Service publie par l'extension de demonstration.
 * Objet C++ simple : le registre accepte tout type partage (UObject ou non).
 */
struct FScenoHelloService
{
	FString Greeting;

	FString MakeMessage(const FString& Name) const
	{
		return FString::Printf(TEXT("%s, %s !"), *Greeting, *Name);
	}
};

/**
 * Extension de validation de l'etape 01.
 *
 * Elle ne fait rien d'utile pour le produit : son role est de prouver que le contrat
 * IScenoExtension fonctionne de bout en bout (activation, service, desactivation,
 * chargement/dechargement a chaud du module).
 */
class SCENOHELLOEXTENSION_API FScenoHelloExtension : public IScenoExtension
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
