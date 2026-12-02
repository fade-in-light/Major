// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "UScenoStaticMeshComponent.generated.h"

/**
 * Composant de mesh statique ScenoSuite.
 *
 * Nanite est active au niveau du UStaticMesh (a l'import / au build) ;
 * ce composant expose l'etat et force les ombres. Les meshes dynamiques
 * non compatibles Nanite gardent le chemin LOD classique.
 */
UCLASS(ClassGroup = (Sceno), meta = (BlueprintSpawnableComponent))
class SCENOCORE_API UScenoStaticMeshComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:
	UScenoStaticMeshComponent();

	/** Vrai si le mesh associe a des donnees Nanite valides. */
	UFUNCTION(BlueprintPure, Category = "Sceno|Rendering")
	bool IsNaniteEnabled() const;
};
