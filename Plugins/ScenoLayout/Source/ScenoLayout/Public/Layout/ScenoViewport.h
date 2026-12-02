// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Vector/ScenoVecTypes.h"
#include "ScenoViewport.generated.h"

/**
 * Fenetre de vue sur une feuille : reference une vue 2D (etape 13) et son cadre papier.
 *
 * `Scale` est l'echelle nominale du viewport (0,02 = 1:50) ; le rendu du dossier adapte la vue
 * au cadre (`FitScale`) et `bLockScale` interdit a l'editeur de la modifier au redimensionnement.
 */
USTRUCT()
struct SCENOLAYOUT_API FScenoViewport
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid Id;

	UPROPERTY()
	FGuid DrawingViewId;

	UPROPERTY()
	FScenoVec2 RectMinMm;

	UPROPERTY()
	FScenoVec2 RectSizeMm = FScenoVec2(100.0, 80.0);

	UPROPERTY()
	double Scale = 0.02; // 1:50

	UPROPERTY()
	bool bLockScale = true;

	UPROPERTY()
	FString Label;

	bool IsValid() const { return RectSizeMm.X > 0.0 && RectSizeMm.Y > 0.0; }
};
