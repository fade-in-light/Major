// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Photo/ScenoPhotometry.h"
#include "LuxMapper.generated.h"

/**
 * Occlusion d'un echantillon. L'appelant fait le raycast (ligne de vue point-source) :
 * renvoie true si le lien est traite, et OutTransmission dans [0, 1] (0 = bloque).
 * Laisser le delegate non lie = aucune occlusion.
 */
DECLARE_DELEGATE_RetVal_FourParams(bool, FScenoPhotoOcclusionDelegate,
	const FVector& /*SourceCm*/, const FVector& /*PointCm*/, int32 /*SourceIndex*/, float& /*OutTransmission*/);

/** Grille d'echantillons d'eclairement, dans le plan defini par Origin/Axes. */
USTRUCT()
struct SCENOPHOTOMETRY_API FScenoLuxGrid
{
	GENERATED_BODY()

	UPROPERTY()
	FVector OriginCm = FVector::ZeroVector;

	UPROPERTY()
	FVector AxisXCm = FVector(1.0, 0.0, 0.0);

	UPROPERTY()
	FVector AxisYCm = FVector(0.0, 1.0, 0.0);

	UPROPERTY()
	int32 CountX = 0;

	UPROPERTY()
	int32 CountY = 0;

	/** Pas d'echantillonnage, en cm (5 a 10 cm pour la v1). */
	UPROPERTY()
	float SpacingCm = 5.f;

	/** Facteur de maintenance applique lors du dernier calcul. */
	UPROPERTY()
	float MaintenanceFactor = 0.8f;

	/** Lux, index [y * CountX + x]. */
	UPROPERTY()
	TArray<float> Lux;

	int32 Num() const { return Lux.Num(); }

	FVector SamplePositionCm(int32 X, int32 Y) const;

	float SampleLux(int32 X, int32 Y) const;

	void ResetSamples(int32 InCountX, int32 InCountY, float InSpacingCm);
};

/** Statistiques du panneau Photometrie. */
USTRUCT()
struct SCENOPHOTOMETRY_API FScenoLuxStats
{
	GENERATED_BODY()

	UPROPERTY()
	float LuxAtPoint = 0.f;

	UPROPERTY()
	float AverageLux = 0.f;

	UPROPERTY()
	float MinLux = 0.f;

	UPROPERTY()
	float MaxLux = 0.f;

	UPROPERTY()
	int32 SampleCount = 0;
};

/** Entree de legende des fausses couleurs. */
USTRUCT()
struct SCENOPHOTOMETRY_API FScenoLuxLegendEntry
{
	GENERATED_BODY()

	UPROPERTY()
	float MinLux = 0.f;

	UPROPERTY()
	float MaxLux = 0.f;

	UPROPERTY()
	FLinearColor Color = FLinearColor::Black;

	UPROPERTY()
	FString Label;
};

/** Etat complet du panneau « Photometrie » (source, lux, moyenne, min/max, MF, legende). */
USTRUCT()
struct SCENOPHOTOMETRY_API FScenoPhotometryPanel
{
	GENERATED_BODY()

	UPROPERTY()
	FString SelectedSourceId;

	UPROPERTY()
	FScenoLuxStats Stats;

	UPROPERTY()
	float MaintenanceFactor = 0.8f;

	UPROPERTY()
	TArray<FScenoLuxLegendEntry> Legend;

	/** Hypotheses affichees avec le resultat : pas d'indirect, occlusion raycast, etc. */
	UPROPERTY()
	FString Assumptions;
};

/**
 * Cartographie CPU (v1) : echantillonne une grille, somme les sources et ecrit les lux.
 * La fonction est pure et sans etat : l'appelant peut la lancer sur un worker (AsyncTask) puis
 * appliquer le resultat au materiau M_ScenoFalseColor.
 */
class SCENOPHOTOMETRY_API FScenoLuxMapper
{
public:
	/** Remplit InOutGrid.Lux. Au-dela de 4 millions d'echantillons, refuse (message explicite). */
	static bool Map(const TArray<FScenoPhotoSource>& Sources, FScenoLuxGrid& InOutGrid,
		const FScenoPhotoOcclusionDelegate& Occlusion, FString& OutError);

	/** Min / moyenne / max sur la grille et lux au point demande (echantillon le plus proche). */
	static FScenoLuxStats ComputeStats(const FScenoLuxGrid& Grid, const FVector& PointCm);

	/** Etat du panneau, construit a partir de la meme grille que le CSV. */
	static FScenoPhotometryPanel BuildPanel(const FScenoLuxGrid& Grid,
		const TArray<FScenoPhotoSource>& Sources, const FString& SelectedSourceId, const FVector& PointCm);

	/** Applique un nouveau facteur de maintenance sans recalculer la geometrie (E est lineaire en MF). */
	static void RescaleMaintenance(FScenoLuxGrid& Grid, float NewMaintenanceFactor);

	/** CSV UTF-8 (avec BOM) : entetes, hypotheses, puis x_cm,y_cm,lux. */
	static FString ExportCsv(const FScenoLuxGrid& Grid, const FScenoPhotometryPanel& Panel);

	static bool WriteCsvFile(const FString& FilePath, const FScenoLuxGrid& Grid,
		const FScenoPhotometryPanel& Panel, FString& OutError);

	/**
	 * Fausses couleurs : echelle log entre 1 lx et MaxLux, bleu -> vert -> rouge.
	 * La meme rampe est utilisee par le materiau M_ScenoFalseColor (parametres Lux, MaxLux).
	 */
	static FLinearColor FalseColor(float Lux, float MaxLux);

	/** Six bandes logarithmiques et leurs couleurs, pour la legende du panneau. */
	static void BuildLegend(float MaxLux, TArray<FScenoLuxLegendEntry>& OutLegend);
};
