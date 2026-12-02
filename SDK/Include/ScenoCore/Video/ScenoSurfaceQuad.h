// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Quadrilatere de mapping video (surface LED, cyclo, sol).
 *
 * Coins dans l'ordre haut-gauche, haut-droit, bas-droit, bas-gauche, en espace local de la
 * surface. Le passage point -> UV resout l'interpolation bilineaire inverse par Newton
 * (quadrilatere plan) ; l'aller UV -> point est exact.
 */
struct SCENOCORE_API FScenoSurfaceQuad
{
	static constexpr int32 NumCorners = 4;

	FVector Corners[NumCorners] = {
		FVector(0.0, -256.0, 144.0),
		FVector(0.0, 256.0, 144.0),
		FVector(0.0, 256.0, -144.0),
		FVector(0.0, -256.0, -144.0)
	};

	void SetCorner(int32 Index, const FVector& Point);
	FVector GetCorner(int32 Index) const;

	/** Vrai si le quadrilatere a une aire exploitable. */
	bool IsValid() const;

	/** UV (0..1) -> point du quadrilatere (bilineaire, exact). */
	FVector UVToPoint(const FVector2D& UV) const;

	/**
	 * Point -> UV. Le point est projete sur le plan du quadrilatere avant resolution.
	 * @return false si le quadrilatere est degenere ou si la resolution ne converge pas.
	 */
	bool PointToUV(const FVector& Point, FVector2D& OutUV) const;

	/** Erreur d'aller-retour maximale sur les quatre coins (cm). */
	float GetRoundTripErrorCm() const;

	/** Distance maximale entre les coins de deux quadrilateres (cm). */
	float GetMaxCornerDistance(const FScenoSurfaceQuad& Other) const;

	/** Serialisation « x,y,z;x,y,z;... ». */
	FString Serialize() const;
	static bool Deserialize(const FString& Value, FScenoSurfaceQuad& OutQuad);
};
