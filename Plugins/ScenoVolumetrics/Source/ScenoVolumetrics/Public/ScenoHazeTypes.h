// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScenoHazeTypes.generated.h"

/**
 * Parametres du milieu diffusant (fumee / brouillard de scene).
 * Density et Turbulence sont normalises dans [0,1].
 */
USTRUCT(BlueprintType)
struct SCENOVOLUMETRICS_API FScenoHazeSettings
{
	GENERATED_BODY()

	/** Densite globale du milieu, 0 = vide, 1 = dense. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Density = 0.35f;

	/** Couleur du milieu (albedo de diffusion). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze")
	FLinearColor HazeColor = FLinearColor(0.82f, 0.86f, 0.92f, 1.f);

	/** Vent applique aux bouffees Niagara (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze")
	FVector WindVector = FVector(30.f, 0.f, 6.f);

	/** Intensite de turbulence des bouffees, 0 = laminaire, 1 = tres turbulent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Turbulence = 0.5f;

	/** Facteur d'anisotropie de la fonction de phase (g), [-0.99, 0.99]. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze", meta = (ClampMin = "-0.99", ClampMax = "0.99"))
	float Anisotropy = 0.6f;

	/** Nombre de bouffees locales vise (0 = pas de pockets Niagara). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze", meta = (ClampMin = "0", ClampMax = "2000"))
	int32 PocketCount = 400;

	/** Borne toutes les valeurs dans leurs plages valides. */
	void Sanitize()
	{
		Density = FMath::Clamp(Density, 0.f, 1.f);
		Turbulence = FMath::Clamp(Turbulence, 0.f, 1.f);
		Anisotropy = FMath::Clamp(Anisotropy, -0.99f, 0.99f);
		PocketCount = FMath::Clamp(PocketCount, 0, 2000);
	}
};

/** Niveau de qualite applique aux parametres volumetriques et Lumen. */
UENUM(BlueprintType)
enum class EScenoVolumetricQuality : uint8
{
	Low UMETA(DisplayName = "Low"),
	Medium UMETA(DisplayName = "Medium"),
	High UMETA(DisplayName = "High")
};
