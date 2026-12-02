// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ScenoHazeTypes.h"
#include "UScenoHazeComponent.generated.h"

class UExponentialHeightFogComponent;
class UNiagaraComponent;
class UScenoBeamComponent;

/**
 * Pilote le milieu diffusant d'une scene : brouillard volumetrique PBR
 * (Exponential Height Fog) et, si fourni, un systeme Niagara de bouffees.
 * Aucun Tick : tout passe par ApplySettings().
 */
UCLASS(ClassGroup = (Sceno), meta = (BlueprintSpawnableComponent))
class SCENOVOLUMETRICS_API UScenoHazeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UScenoHazeComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze")
	FScenoHazeSettings Settings;

	/** Debit Niagara a densite nulle (particules/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze|Niagara", meta = (ClampMin = "0.0"))
	float MinSpawnRate = 0.f;

	/** Debit Niagara a densite maximale (particules/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze|Niagara", meta = (ClampMin = "0.0"))
	float MaxSpawnRate = 220.f;

	/** Brouillard volumetrique cible (optionnel). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze")
	TObjectPtr<UExponentialHeightFogComponent> HeightFog = nullptr;

	/** Systeme Niagara de bouffees cible (optionnel, NS_ScenoHaze). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze")
	TObjectPtr<UNiagaraComponent> HazeParticles = nullptr;

	/** Applique Settings au brouillard et au Niagara. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Haze")
	void ApplySettings();

	/** Densite globale (0..1). */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Haze")
	void SetDensity(float InDensity);

	/** Vent des bouffees (cm/s). */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Haze")
	void SetWind(FVector InWind);

	/** Turbulence des bouffees (0..1). */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Haze")
	void SetTurbulence(float InTurbulence);

	UFUNCTION(BlueprintPure, Category = "Sceno|Haze")
	float GetDensity() const { return Settings.Density; }

	/**
	 * Opacite a appliquer a un cone de faisceau pour un rendu coherent avec le haze.
	 * Plus de fumee = faisceau plus visible, sans empilement additif non borne.
	 */
	UFUNCTION(BlueprintPure, Category = "Sceno|Haze")
	float GetBeamOpacityScale() const;

	/** Applique le haze a une liste de faisceaux (modulation d'opacite). */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Haze")
	void ApplyToBeams(const TArray<UScenoBeamComponent*>& Beams);

protected:
	virtual void BeginPlay() override;

private:
	/** Pousse les parametres utilisateur Niagara (User.Density, ...). */
	void PushToNiagara();
};
