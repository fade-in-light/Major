// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Conventions d'unites de ScenoSuite (etape E02, decision D3).
 *
 * Regle unique : le metier (persistance, calculs, API C++) raisonne en metres
 * SI, en double. Unreal travaille en centimetres ; la conversion n'a lieu
 * qu'a la frontiere Unreal (acteurs, composants, FVector construits pour le
 * moteur) et passe obligatoirement par les fonctions de ce fichier.
 *
 * Corollaire : aucun facteur 100 en dur dans le code metier. Un "* 100" ou
 * "/ 100" hors de ce fichier est une erreur de convention, sauf pourcentage.
 *
 * Angles : degres des deux cotes (UE et metier), aucune conversion.
 * Focales : millimetres des deux cotes (convention optique), aucune conversion.
 */
namespace ScenoUnits
{
	/** Centimetres par metre : facteur unique de la frontiere Unreal. */
	static constexpr double CentiPerMeter = 100.0;

	/** Millimetres par metre : plans techniques (cotation) et tolerances d'atelier. */
	static constexpr double MilliPerMeter = 1000.0;

	/** Millimetres par centimetre. */
	static constexpr double MilliPerCenti = 10.0;

	// ---------------------------------------------------------------------
	// Longueurs scalaires : metres metier <-> centimetres Unreal
	// ---------------------------------------------------------------------

	/** Metres metier -> centimetres Unreal. */
	FORCEINLINE double ToUe(double Meters)
	{
		return Meters * CentiPerMeter;
	}

	/** Centimetres Unreal -> metres metier. */
	FORCEINLINE double FromUe(double UnrealCm)
	{
		return UnrealCm / CentiPerMeter;
	}

	// Variantes float : les setters du moteur (SetAttenuationRadius,
	// SetWorldScale3D...) prennent des float. Passer un float ou un double,
	// jamais un entier nu : un entier n'a pas d'unite lisible.
	FORCEINLINE float ToUe(float Meters)
	{
		return static_cast<float>(ToUe(static_cast<double>(Meters)));
	}

	FORCEINLINE float FromUe(float UnrealCm)
	{
		return static_cast<float>(FromUe(static_cast<double>(UnrealCm)));
	}

	// ---------------------------------------------------------------------
	// Millimetres : plans, fleches de flambage, tolerances
	// ---------------------------------------------------------------------

	FORCEINLINE double MilliToMeters(double Millimeters)
	{
		return Millimeters / MilliPerMeter;
	}

	FORCEINLINE double MetersToMilli(double Meters)
	{
		return Meters * MilliPerMeter;
	}

	FORCEINLINE double MilliToUe(double Millimeters)
	{
		return ToUe(MilliToMeters(Millimeters));
	}

	// ---------------------------------------------------------------------
	// Vecteurs : positions, directions, dimensions
	// ---------------------------------------------------------------------

	/** Position ou dimension metier (m) -> vecteur Unreal (cm). */
	FORCEINLINE FVector VectorToUe(const FVector& Meters)
	{
		return FVector(ToUe(Meters.X), ToUe(Meters.Y), ToUe(Meters.Z));
	}

	/** Vecteur Unreal (cm) -> position ou dimension metier (m). */
	FORCEINLINE FVector VectorFromUe(const FVector& UnrealCm)
	{
		return FVector(FromUe(UnrealCm.X), FromUe(UnrealCm.Y), FromUe(UnrealCm.Z));
	}

	FORCEINLINE FVector2D Vector2DToUe(const FVector2D& Meters)
	{
		return FVector2D(ToUe(Meters.X), ToUe(Meters.Y));
	}

	FORCEINLINE FVector2D Vector2DFromUe(const FVector2D& UnrealCm)
	{
		return FVector2D(FromUe(UnrealCm.X), FromUe(UnrealCm.Y));
	}

	// ---------------------------------------------------------------------
	// Angles : identite volontaire, documente la convention
	// ---------------------------------------------------------------------

	/** Rotations metier (degres) -> Unreal (degres) : aucune conversion. */
	FORCEINLINE FRotator RotationToUe(const FRotator& Degrees)
	{
		return Degrees;
	}

	/** Rotations Unreal (degres) -> metier (degres) : aucune conversion. */
	FORCEINLINE FRotator RotationFromUe(const FRotator& Degrees)
	{
		return Degrees;
	}
}
