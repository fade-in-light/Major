// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Photo/ScenoPhotometricProfile.h"
#include "ScenoPhotometry.generated.h"

/**
 * Photometrie d'un projecteur dans la scene (etape 16).
 *
 * Unites : positions en centimetres (convention UE), distances de calcul en metres, intensite en
 * candelas, eclairement en lux. `E = I(theta) * cos(theta) / d^2`, avec theta mesure depuis l'axe
 * optique et d en metres. Le facteur de maintenance, le dimming et les attenuations gobo/frost/iris
 * multiplient lineairement le resultat.
 *
 * Limites affichees par l'API : pas d'eclairage indirect, pas de rebond, pas de diffusion
 * atmospherique ; l'occlusion est fournie par l'appelant (raycast) et n'est jamais inventee ici.
 */

/** Source photometrique placee dans la scene. */
USTRUCT()
struct SCENOPHOTOMETRY_API FScenoPhotoSource
{
	GENERATED_BODY()

	UPROPERTY()
	FString Id;

	UPROPERTY()
	FScenoPhotometricProfile Profile;

	UPROPERTY()
	FVector PositionCm = FVector::ZeroVector;

	/** Axe optique (direction visee), normalise par PrepareSource. */
	UPROPERTY()
	FVector AimDirection = FVector(0.0, 0.0, -1.0);

	/** Reference de roulis pour definir le plan C0, normalisee par PrepareSource. */
	UPROPERTY()
	FVector UpDirection = FVector(1.0, 0.0, 0.0);

	/** 1 = pleine puissance. */
	UPROPERTY()
	float Dimming = 1.f;

	/** Transmission du frost (0..1), issue de l'etape 04 (`FScenoOptics::Frost`). */
	UPROPERTY()
	float FrostTransmission = 1.f;

	/** Transmission de l'iris (0..1). */
	UPROPERTY()
	float IrisTransmission = 1.f;

	/** Transmission du gobo (0..1) ; un gobo bloqueur vaut 0. */
	UPROPERTY()
	float GoboTransmission = 1.f;

	UPROPERTY()
	bool bEnabled = true;
};

/** Resultat geometrique d'un point vu depuis une source. */
struct SCENOPHOTOMETRY_API FScenoPhotoDirection
{
	/** Distance source-point, en metres. */
	float DistanceM = 0.f;

	/** Angle depuis l'axe optique (gamma), en degres. */
	float VerticalDeg = 0.f;

	/** Azimut dans le plan perpendiculaire a l'axe (plan C), en degres [0, 360). */
	float HorizontalDeg = 0.f;

	/** cos(theta) : facteur de cosinus de la loi d'eclairement. */
	float CosTheta = 0.f;

	/** Le point est devant le projecteur (cosTheta > 0). */
	bool bInFront = false;
};

namespace ScenoPhotometry
{
	/** 1 lux = 1/10.7639104 foot-candle (pied-bougie). */
	constexpr float LuxPerFootCandle = 10.7639104f;

	/** Normalise l'orientation et valide le profil. SortError est renseigne en cas d'echec. */
	SCENOPHOTOMETRY_API bool PrepareSource(FScenoPhotoSource& Source, FString& OutError);

	/** Distance, angle vertical, azimut et cosinus du point vu depuis la source. */
	SCENOPHOTOMETRY_API FScenoPhotoDirection ComputeDirection(
		const FScenoPhotoSource& Source, const FVector& PointCm);

	/** Eclairement d'une source en un point, en lux, maintenance factor inclus. */
	SCENOPHOTOMETRY_API float IlluminanceLux(const FScenoPhotoSource& Source, const FVector& PointCm,
		float MaintenanceFactor = 0.8f);

	/** Somme lineaire des eclairements de toutes les sources actives, en lux. */
	SCENOPHOTOMETRY_API float SumIlluminanceLux(const TArray<FScenoPhotoSource>& Sources,
		const FVector& PointCm, float MaintenanceFactor = 0.8f);

	/** Conversion d'affichage : lux -> foot-candles. */
	SCENOPHOTOMETRY_API float LuxToFootCandles(float Lux);

	/** Conversion d'affichage : foot-candles -> lux. */
	SCENOPHOTOMETRY_API float FootCandlesToLux(float FootCandles);

	/** Facteur multiplicatif commun (dimming x transmissions) d'une source. */
	SCENOPHOTOMETRY_API float SourceTransmission(const FScenoPhotoSource& Source);
}
