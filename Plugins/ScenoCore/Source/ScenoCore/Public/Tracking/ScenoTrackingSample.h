// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScenoUnits.h"

/**
 * Conversions de repere pour le tracking.
 *
 * Conventions retenues (documentees dans Tests/Perf/Step10.md) :
 *  - PSN / RTTrPM : metres, main droite.
 *      Y-up (defaut PSN) : X = droite, Y = haut, Z = avant.
 *      Z-up (option PSN) : X = droite, Y = avant, Z = haut.
 *  - Unreal : centimetres, main gauche, Z-up : X = avant, Y = droite, Z = haut.
 *
 * Le changement de main (determinant -1) est une reflexion : les positions suivent la
 * matrice de passage et le sens des rotations s'inverse, ce qui revient a retourner l'axe
 * du quaternion en conservant son angle.
 */
namespace ScenoTracking
{
	/** Matrice de passage appliquee a un vecteur exprime en metres (sans mise a l'echelle). */
	FORCEINLINE FVector MapAxisToUnreal(const FVector& Vector, bool bSourceZUp)
	{
		return bSourceZUp
			? FVector(Vector.Y, Vector.X, Vector.Z)
			: FVector(Vector.Z, -Vector.X, Vector.Y);
	}

	/** Position source (metres) -> Unreal (centimetres). */
	FORCEINLINE FVector PositionToUnreal(const FVector& Metres, bool bSourceZUp)
	{
		return ScenoUnits::VectorToUe(MapAxisToUnreal(Metres, bSourceZUp));
	}

	/** Orientation source (quaternion, repere main droite) -> Unreal (main gauche). */
	FORCEINLINE FQuat RotationToUnreal(const FQuat& Source, bool bSourceZUp)
	{
		const FQuat Normalized = Source.GetNormalized();
		const FVector Axis = MapAxisToUnreal(Normalized.GetRotationAxis(), bSourceZUp);
		const float Angle = Normalized.GetAngle();
		return FQuat(-Axis, Angle);
	}
}

/** Une pose de tracker, deja convertie en repere Unreal. */
struct FScenoTrackedSample
{
	/** Cle stable du tracker dans la scene : « PSN.3 », « RTTRPM.7 ». */
	FName Key;
	FString Name;
	FVector PositionCm = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	/** Vitesse en cm/s, utilisee pour la prediction courte (compensation de latence). */
	FVector VelocityCmPerSecond = FVector::ZeroVector;
	/** Horodatage de reception local (FPlatformTime::Seconds), mesure cote thread de reception. */
	double ReceiveSeconds = 0.0;
	/** Timestamp du protocole, en secondes (0 si le flux n'en fournit pas). */
	double SourceSeconds = 0.0;
	uint32 Sequence = 0;

	FTransform ToTransform() const { return FTransform(Rotation, PositionCm); }
};
