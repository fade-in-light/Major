// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Calc/ScenoStructuralModel.h"
#include "Calc/SafetyFactors.h"
#include "Calc/TrussSolver.h"
#include "ScenoRiggingOverlay.generated.h"

/**
 * Visualisation des charges pour la vue 3D (etape 15).
 *
 * Le projet n'a pas de rendu temps reel pour les structures : l'overlay est la couche de donnees
 * que consomme une vue 3D (ou l'overlay de l'editeur). Il porte, pour chaque pont, sa couleur
 * d'utilisation (vert / orange / rouge), l'axe reel entre les deux points de levage et la ligne de
 * fleche exageree (x100 par defaut), et pour chaque point de levage sa charge, sa capacite et son
 * etiquette.
 */

/** Pont colore et deforme. */
USTRUCT()
struct SCENORIGGING_API FScenoRiggingSpanVisual
{
	GENERATED_BODY()

	UPROPERTY()
	FString SpanId;

	UPROPERTY()
	EScenoRiggingStatus Status = EScenoRiggingStatus::Unknown;

	UPROPERTY()
	FLinearColor Color = FLinearColor(0.5f, 0.5f, 0.5f, 1.0f);

	UPROPERTY()
	double Utilization = 0.0;

	/** Axe du pont (2 points, cm) : positions des deux points de levage. */
	UPROPERTY()
	TArray<FVector> AxisPoints;

	/** Ligne de fleche exageree (cm), meme nombre de points que l'echantillonnage. */
	UPROPERTY()
	TArray<FVector> DeflectionPoints;

	/** Facteur d'exageration applique a la fleche (100 par defaut). */
	UPROPERTY()
	double Exaggeration = 100.0;

	UPROPERTY()
	double MaxDeflectionMm = 0.0;

	/** Etiquette prete a afficher : "P1 35 % - f 25,4 mm (x100)". */
	UPROPERTY()
	FString Label;
};

/** Point de levage annote. */
USTRUCT()
struct SCENORIGGING_API FScenoRiggingHoistVisual
{
	GENERATED_BODY()

	UPROPERTY()
	FString HoistId;

	UPROPERTY()
	FVector Position = FVector::ZeroVector;

	UPROPERTY()
	double LoadKg = 0.0;

	UPROPERTY()
	double CapacityKg = 0.0;

	UPROPERTY()
	double SafetyFactor = 0.0;

	UPROPERTY()
	EScenoRiggingStatus Status = EScenoRiggingStatus::Unknown;

	UPROPERTY()
	FLinearColor Color = FLinearColor(0.5f, 0.5f, 0.5f, 1.0f);

	/** Etiquette : "H1 120/250 kg (2,08:1)". */
	UPROPERTY()
	FString Label;
};

/** Entree de legende : un etat et son nombre d'elements. */
USTRUCT()
struct SCENORIGGING_API FScenoRiggingLegendEntry
{
	GENERATED_BODY()

	UPROPERTY()
	EScenoRiggingStatus Status = EScenoRiggingStatus::Unknown;

	UPROPERTY()
	FLinearColor Color = FLinearColor(0.5f, 0.5f, 0.5f, 1.0f);

	UPROPERTY()
	FString Label;

	UPROPERTY()
	int32 Count = 0;
};

/** Overlay complet d'une structure. */
USTRUCT()
struct SCENORIGGING_API FScenoRiggingOverlay
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FScenoRiggingSpanVisual> Spans;

	UPROPERTY()
	TArray<FScenoRiggingHoistVisual> Hoists;

	UPROPERTY()
	TArray<FScenoRiggingLegendEntry> Legend;

	UPROPERTY()
	int32 NumCritical = 0;

	UPROPERTY()
	int32 NumWarnings = 0;
};

namespace ScenoRiggingOverlayBuilder
{
	/**
	 * Construit l'overlay depuis un resultat de calcul.
	 * @param Exaggeration facteur applique a la fleche (x100 par defaut).
	 * @param Samples nombre de points de la ligne deformee (65 par defaut).
	 */
	SCENORIGGING_API bool Build(const FScenoStructure& Structure, const FScenoStructureResult& Result,
		FScenoRiggingOverlay& OutOverlay, FString& OutError, double Exaggeration = 100.0, int32 Samples = 65);
}
