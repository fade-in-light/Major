// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScenoPhotometricProfile.generated.h"

/**
 * Symetrie horizontale d'une distribution photometrique.
 *
 * Reprend les codes EULUMDAT (0 a 4). Les fichiers IES n'ont pas de champ de symetrie :
 * le parseur la deduit de l'etendue des plans C (un seul plan = revolution, 0-90 = quadrant,
 * 0-180 = plan C0-C180, 270-360 + 0-90 = plan C90-C270, 0-360 = aucun repli).
 */
UENUM()
enum class EScenoPhotoSymmetry : uint8
{
	None,
	/** Symetrie de revolution autour de l'axe optique. */
	Rotational,
	/** Symetrie par rapport au plan C0-C180. */
	PlaneC0C180,
	/** Symetrie par rapport au plan C90-C270. */
	PlaneC90C270,
	/** Symetrie sur les quatre quadrants (plans C stockes de 0 a 90). */
	Quadrant,
};

/**
 * Profil photometrique d'un projecteur (etape 16).
 *
 * Les intensites sont stockees en candelas absolues, indexees `[planC * NumVerticals + vertical]`,
 * et les angles en degres. Le multiplicateur du fichier (IES) ou le flux total (LDT) est deja
 * applique a la lecture : la matrice est directement exploitable pour le calcul en lux.
 */
USTRUCT()
struct SCENOPHOTOMETRY_API FScenoPhotometricProfile
{
	GENERATED_BODY()

	/** Angles verticaux (gamma), croissants, en degres, 0 = axe optique. */
	UPROPERTY()
	TArray<float> VerticalAnglesDeg;

	/** Angles horizontaux (plans C), croissants, en degres. */
	UPROPERTY()
	TArray<float> HorizontalAnglesDeg;

	/** Intensite en candelas, index [planC * NumVerticals + vertical]. */
	UPROPERTY()
	TArray<float> Candela;

	/** Flux total des lampes (lm). Pour un IES absolu (lumens = -1), flux integre de la distribution. */
	UPROPERTY()
	float LuminousFluxLm = 0.f;

	UPROPERTY()
	float ColorTemperatureK = 6500.f;

	/** Angle de faisceau a 50 % du maximum, dans le plan de la plus forte intensite. */
	UPROPERTY()
	float BeamAngleDeg = 0.f;

	/** Angle de champ a 10 % du maximum, dans le plan de la plus forte intensite. */
	UPROPERTY()
	float FieldAngleDeg = 0.f;

	UPROPERTY()
	FString Name;

	UPROPERTY()
	FString Manufacturer;

	UPROPERTY()
	FString SourceFile;

	UPROPERTY()
	EScenoPhotoSymmetry Symmetry = EScenoPhotoSymmetry::None;

	/** Multiplicateur applique a la matrice (1 si deja integre). Trace pour l'audit. */
	UPROPERTY()
	float AppliedMultiplier = 1.f;

	int32 NumVerticals() const { return VerticalAnglesDeg.Num(); }
	int32 NumHorizontals() const { return HorizontalAnglesDeg.Num(); }

	/** Verifie la coherence des tailles, des angles et des intensites. */
	bool IsValid(FString& OutError) const;

	/**
	 * Candelas a un couple d'angles, sans interpolation horizontale cachee :
	 * repli de symetrie puis interpolation bilineaire (angles hors table = bornes).
	 */
	float CandelaAt(float VerticalDeg, float HorizontalDeg) const;

	/** Renseigne BeamAngleDeg et FieldAngleDeg a partir de la matrice. */
	void ComputeBeamFieldAngles();

	/** Integre la distribution sur la sphere (trapezes) pour obtenir le flux emis, en lumens. */
	float EstimateFluxLm() const;

	/** Angle horizontal ramene dans la plage des plans stockes selon la symetrie. */
	float FoldHorizontalAngle(float HorizontalDeg) const;
};
