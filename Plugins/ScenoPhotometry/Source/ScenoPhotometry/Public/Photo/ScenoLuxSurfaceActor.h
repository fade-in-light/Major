// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Photo/LuxMapper.h"
#include "ScenoLuxSurfaceActor.generated.h"

class UStaticMeshComponent;

/**
 * Surface d'echantillonnage de la photometrie.
 *
 * Le plan materialise la grille ; les points sont dessines en fausses couleurs. Le calcul reste
 * CPU (FScenoLuxMapper) et n'ecrit aucune texture : le materiau M_ScenoFalseColor est scalaire,
 * il ne peut pas afficher une carte spatiale sans texture dynamique.
 */
UCLASS()
class SCENOPHOTOMETRY_API AScenoLuxSurfaceActor : public AActor
{
	GENERATED_BODY()

public:
	AScenoLuxSurfaceActor();

	/** Reconstruit la grille (origine = coin, axes unitaires, pas en cm). */
	void ConfigureGrid(const FVector& OriginCm, const FVector& AxisXCm, const FVector& AxisYCm,
		int32 CountX, int32 CountY, float SpacingCm);

	/** Calcule les lux de toutes les sources, puis met a jour le panneau et le debug. */
	bool ComputeFromSources(const TArray<FScenoPhotoSource>& Sources, float MaintenanceFactor,
		FString& OutError);

	FScenoLuxStats GetStats(const FVector& PointCm) const;
	const FScenoLuxGrid& GetGrid() const { return Grid; }
	const FScenoPhotometryPanel& GetPanel() const { return Panel; }
	bool ExportCsv(const FString& FilePath, FString& OutError) const;

	/** Dessine les echantillons en fausses couleurs (0 = pas de dessin). */
	void DrawFalseColor(float DurationSeconds) const;

	/** Oriente et dimensionne le plan sur la grille. */
	void RefreshPlane();

protected:
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, Category = "Sceno|Photometry")
	UStaticMeshComponent* Plane = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Sceno|Photometry")
	FScenoLuxGrid Grid;

	UPROPERTY(VisibleAnywhere, Category = "Sceno|Photometry")
	FScenoPhotometryPanel Panel;

	UPROPERTY(EditAnywhere, Category = "Sceno|Photometry")
	bool bDrawFalseColor = true;
};
