// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

/**
 * Effet cumulé des accessoires d'une fixture sur son faisceau (E15).
 *
 * Valeurs *chiffrées*, pas de rendu : ce que le calcul doit porter est la perte de flux, le
 * virage de couleur et l'élargissement du faisceau. Le rendu consomme ces trois nombres ; un
 * test peut les vérifier sans GPU.
 */
struct SCENODATA_API FScenoAccessoryEffect
{
	/** Produit des transmissions (1 = aucun accessoire). */
	double Transmission = 1.0;
	/** Somme des virages de température, en mired. */
	double MiredShift = 0.0;
	/** Température résultante en kelvins. */
	double Kelvin = 6500.0;
	/** Angle de faisceau résultant, en degrés. */
	double BeamAngleDegrees = 0.0;
	/** Nombre de gobos traversés (un gobo coupe le faisceau, il ne le colore pas). */
	int32 GoboCount = 0;
	bool bHasIris = false;

	/** Lux à la même distance : seule la transmission compte. */
	double Lux(double BaseLux) const { return BaseLux * Transmission; }

	/** Vrai si le faisceau est modifié d'une manière visible. */
	bool HasVisibleEffect() const
	{
		return Transmission < 0.999 || GoboCount > 0 || bHasIris || BeamAngleDegrees > 0.0;
	}
};

/**
 * Photométrie des accessoires.
 *
 * Convention : la température se combine en **mired** (1e6 / K), pas en kelvins — une CTB
 * ajoutée à une CTO s'additionne en mired, ce qui est la seule façon d'obtenir un résultat
 * juste. Un diffuseur **remplace** l'angle du faisceau (le plus large gagne) : deux frosts
 * empilés n'élargissent pas deux fois.
 */
namespace ScenoAccessories
{
	/** Température de référence d'un projecteur sans gélatine. */
	inline constexpr double ReferenceKelvin = 6500.0;

	/** Bornes de sécurité : hors de ces valeurs, la conversion mired n'a plus de sens. */
	inline constexpr double MinKelvin = 1000.0;
	inline constexpr double MaxKelvin = 40000.0;

	SCENODATA_API double MiredFromKelvin(double Kelvin);
	SCENODATA_API double KelvinFromMired(double Mired);

	/**
	 * Cumule des accessoires.
	 * @param BaseKelvin température du projecteur nu.
	 * @param BaseBeamAngleDegrees angle du projecteur nu (0 = inconnu).
	 */
	SCENODATA_API FScenoAccessoryEffect Evaluate(const TArray<FScenoAccessory>& Accessories,
		double BaseKelvin, double BaseBeamAngleDegrees);

	/** Effet d'un accessoire seul (raccourci de lecture). */
	SCENODATA_API FScenoAccessoryEffect EvaluateOne(const FScenoAccessory& Accessory,
		double BaseKelvin, double BaseBeamAngleDegrees);
}
