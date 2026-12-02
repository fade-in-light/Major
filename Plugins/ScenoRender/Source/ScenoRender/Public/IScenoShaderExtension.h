// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "IScenoShaderExtension.generated.h"

class UMaterialInterface;

UINTERFACE(MinimalAPI, BlueprintType)
class UScenoShaderExtension : public UInterface
{
	GENERATED_BODY()
};

/**
 * Contrat d'extension du pipeline de rendu.
 *
 * Un plugin tiers implemente cette interface pour enregistrer un shader
 * global (.usf) et/ou un materiau sans modifier le moteur ni ScenoSuite.
 *
 * Version d'API : 1 (retrocompatibilite garantie sur une mineure).
 */
class SCENORENDER_API IScenoShaderExtension
{
	GENERATED_BODY()

public:
	/** Identifiant unique du shader (ex. "MyStudio.Beam"). */
	virtual FName GetShaderId() const = 0;

	/** Chemin virtuel du fichier .usf (ex. "/Plugin/MyPlugin/Private/MyBeam.usf"). */
	virtual FString GetShaderSourcePath() const = 0;

	/** Point d'entree HLSL (ex. "ScenoConeMask"). */
	virtual FName GetEntryPoint() const = 0;

	/** Enregistre un materiau utilisable par l'API. Renvoie true si accepte. */
	virtual bool RegisterMaterial(UMaterialInterface* Material) = 0;

	/** Version du contrat pour la compatibilite. */
	virtual int32 GetApiVersion() const { return 1; }
};
