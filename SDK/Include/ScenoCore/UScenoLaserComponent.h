// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Laser/ScenoLaserShow.h"
#include "UScenoLaserComponent.generated.h"

class USpotLightComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;

/**
 * Composant laser.
 * Rend un faisceau + un motif de balayage a partir des points de la frame courante.
 * Parametres : puissance, divergence, couleur, angle de scan, vitesse galvo.
 */
UCLASS(ClassGroup = (Sceno), meta = (BlueprintSpawnableComponent))
class SCENOCORE_API UScenoLaserComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UScenoLaserComponent();

	/** Puissance du laser en watts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser", meta = (ClampMin = "0.0"))
	float PowerWatts = 1.f;

	/** Divergence du faisceau (degres). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser", meta = (ClampMin = "0.0"))
	float DivergenceDeg = 1.f;

	/** Couleur de base du faisceau. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser")
	FLinearColor BeamColor = FLinearColor(0.f, 1.f, 0.f, 1.f);

	/** Angle de scan maximal (degres). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser", meta = (ClampMin = "0.0", ClampMax = "180.0"))
	float ScanAngleDeg = 60.f;

	/** Vitesse du galvanometre (points/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser", meta = (ClampMin = "1.0"))
	float GalvoSpeed = 30000.f;

	/** Frame courante du show (optionnel). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser")
	FScenoLaserFrame CurrentFrame;

	/** Active le spot light physique. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser")
	bool bEnableRealLight = true;

	/** Distance du plan de projection des points de show (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser", meta = (ClampMin = "10.0"))
	float ProjectionDistanceCm = 1200.f;

	/** Diametre d'un point laser dessine (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser", meta = (ClampMin = "0.5"))
	float PointSizeCm = 40.f;

	/** Definit la frame courante et applique le rendu. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Laser")
	void SetFrame(const FScenoLaserFrame& InFrame);

	/** Charge un show et reinitialise le lecteur. */
	void SetShow(const FScenoLaserShow& InShow);

	/**
	 * Applique le timecode maitre : positionne le lecteur, publie la frame courante.
	 * Enregistre l'horodatage applique (pour la mesure de synchronisation).
	 */
	void ApplyTimecode(float TimeSeconds);

	/** Dernier timecode applique (s). */
	float GetLastAppliedTimecode() const { return LastAppliedTimecode; }

	/** Index de la derniere frame publiee (-1 si aucun show). */
	int32 GetLastAppliedFrameIndex() const { return LastAppliedFrameIndex; }

	/** Nombre d'applications de timecode depuis le dernier ResetTimecodeStats(). */
	uint64 GetTimecodeApplyCount() const { return TimecodeApplyCount; }

	/** Remet a zero les statistiques de synchronisation. */
	void ResetTimecodeStats();

	/** Applique les parametres (couleur, puissance, spot light). */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Laser")
	void ApplyLaser();

	/** Interpole entre deux points galvo (utilitaire). */
	static FVector GalvoToWorld(const FVector2D& Galvo, float DistanceCm);

	/** Mesh du faisceau (diagnostic). */
	UStaticMeshComponent* GetBeamMesh() const { return BeamMesh; }

	/** Nombre de points du show reellement dessines sur la derniere frame (blanking exclu). */
	int32 GetRenderedPointCount() const { return RenderedPointCount; }

protected:
	virtual void OnRegister() override;

	UPROPERTY(Transient)
	FScenoLaserShow Show;

	FScenoLaserPlayer Player;
	float LastAppliedTimecode = 0.f;
	int32 LastAppliedFrameIndex = -1;
	uint64 TimecodeApplyCount = 0;

	/** Redessine les points du show (blanking exclu) sur le plan de projection. */
	void RebuildPoints();

	UPROPERTY(Transient) USpotLightComponent* SpotLight = nullptr;
	UPROPERTY(Transient) UStaticMeshComponent* BeamMesh = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* BeamMID = nullptr;
	UPROPERTY(Transient) UInstancedStaticMeshComponent* PointInstances = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* PointMID = nullptr;
	int32 RenderedPointCount = 0;
};