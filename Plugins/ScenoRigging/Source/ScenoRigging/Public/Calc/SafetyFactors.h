// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Calc/ScenoStructuralModel.h"
#include "SafetyFactors.generated.h"

/**
 * Coefficients de securite du spectacle (etape 15).
 *
 * Le coefficient calcule est toujours `capacite / charge reelle` (ou l'inverse du taux
 * d'utilisation). Chaque categorie impose un minimum : sous ce minimum l'element est en alerte
 * rouge, sous 1,25 x le minimum il est en alerte orange (marge faible).
 */

/** Etat d'un element calcule. */
UENUM()
enum class EScenoRiggingStatus : uint8
{
	/** Donnees insuffisantes : aucun calcul possible. */
	Unknown,
	Ok,
	/** Marge faible : coefficient < 1,25 x minimum. */
	Warning,
	/** Coefficient < minimum de la categorie. */
	Critical,
};

namespace ScenoSafetyFactors
{
	/** Coefficient minimal de la categorie (8, 5, 3 ou 7). */
	SCENORIGGING_API double MinimumFor(EScenoRiggingCategory Category);

	/** Seuil d'alerte orange de la categorie (1,25 x minimum). */
	SCENORIGGING_API double WarningThresholdFor(EScenoRiggingCategory Category);

	/**
	 * Etat deduit d'un coefficient de securite.
	 * @param Factor coefficient calcule (0 ou negatif = element non charge : Ok).
	 */
	SCENORIGGING_API EScenoRiggingStatus Classify(double Factor, EScenoRiggingCategory Category);

	SCENORIGGING_API FString CategoryLabel(EScenoRiggingCategory Category);

	/** Libelle court et ASCII, utilisable dans un rapport imprime. */
	SCENORIGGING_API FString StatusLabel(EScenoRiggingStatus Status);

	/** Code couleur de la visualisation : vert / orange / rouge / gris. */
	SCENORIGGING_API FLinearColor StatusColor(EScenoRiggingStatus Status);
}
