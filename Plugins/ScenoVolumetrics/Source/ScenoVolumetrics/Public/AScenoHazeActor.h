// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ScenoHazeTypes.h"
#include "AScenoHazeActor.generated.h"

class UExponentialHeightFogComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UScenoHazeComponent;

/**
 * Acteur pret a l'emploi : brouillard volumetrique + bouffees Niagara.
 * Un seul par scene (le brouillard est global).
 */
UCLASS(ClassGroup = (Sceno), meta = (BlueprintSpawnableComponent))
class SCENOVOLUMETRICS_API AScenoHazeActor : public AActor
{
	GENERATED_BODY()

public:
	AScenoHazeActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sceno|Haze")
	TObjectPtr<UExponentialHeightFogComponent> HeightFog;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sceno|Haze")
	TObjectPtr<UNiagaraComponent> HazeParticles;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sceno|Haze")
	TObjectPtr<UScenoHazeComponent> Haze;

	/** Systeme Niagara des bouffees (NS_ScenoHaze). Vide = pas de particules. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze")
	TSoftObjectPtr<UNiagaraSystem> HazeSystem;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Haze")
	EScenoVolumetricQuality Quality = EScenoVolumetricQuality::Medium;

	/** Applique le niveau de qualite (cvars volumetriques + Lumen). */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Haze")
	void ApplyQuality(EScenoVolumetricQuality InQuality);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;

	/** Charge HazeSystem si present, sinon desactive le composant Niagara. */
	void ResolveHazeSystem();
};
