// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "IScenoExtension.generated.h"

class FScenoServiceRegistry;

/**
 * Contrat d'extension ScenoSuite (v1.0.0, gele).
 *
 * Toute extension est un objet C++ implementant IScenoExtension, fabrique par une
 * fabrique enregistree aupres de FScenoExtensionFactories (voir ScenoExtensionFactory.h)
 * depuis le StartupModule() du module du plugin.
 *
 * Convention : GetExtensionId() doit renvoyer exactement le nom du plugin qui heberge
 * l'extension (ex. plugin "ScenoHelloExtension" -> id "ScenoHelloExtension").
 */
UINTERFACE(MinimalAPI, BlueprintType, meta = (CannotImplementInterfaceInBlueprint))
class UScenoExtension : public UInterface
{
	GENERATED_BODY()
};

class SCENOCORE_API IScenoExtension
{
	GENERATED_BODY()

public:
	/** Identifiant unique et stable de l'extension (nom du plugin hebergeur). */
	virtual FName GetExtensionId() const = 0;

	/** Version semantique de l'extension ("MAJOR.MINOR.PATCH"). */
	virtual FString GetSemanticVersion() const { return TEXT("1.0.0"); }

	/** Identifiants des extensions dont celle-ci depend (activees avant elle). */
	virtual TArray<FName> GetDependencies() const { return TArray<FName>(); }

	/**
	 * Active l'extension et enregistre ses services.
	 * @param Registry Registre de services partage du noyau.
	 * @return false pour refuser l'activation (le noyau annule alors ses services).
	 */
	virtual bool OnActivate(FScenoServiceRegistry& Registry) = 0;

	/** Desactive l'extension ; les services qu'elle possede sont retires d'office. */
	virtual void OnDeactivate() = 0;
};
