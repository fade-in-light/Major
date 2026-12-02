// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "FScenoOptics.h"
#include "UScenoBeamComponent.generated.h"

class UStaticMeshComponent;
class USpotLightComponent;
class UMaterialInstanceDynamic;

/**
 * Composant de faisceau de projecteur.
 * Projette un cone parametrique (mesh engine Cone) avec materiau dynamique.
 * Pas de Tick : mise a jour pilotee par ApplyOptics().
 */
UCLASS(ClassGroup = (Sceno), meta = (BlueprintSpawnableComponent))
class SCENOCORE_API UScenoBeamComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UScenoBeamComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics")
	FScenoOptics Optics;

	/** Applique les parametres optiques au materiau et a la spot light. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Optics")
	void ApplyOptics();

	/** Active/desactive la spot light reelle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics")
	bool bEnableRealLight = true;

	/** Opacite du cone dans le milieu diffusant (0 = invisible, 1 = dense). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HazeOpacity = 0.35f;

	/** Modifie l'opacite du cone en fonction de la densite de haze. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Optics")
	void SetHazeOpacity(float InOpacity);

protected:
	virtual void OnRegister() override;

	UPROPERTY(Transient) UStaticMeshComponent* ConeMesh = nullptr;
	UPROPERTY(Transient) USpotLightComponent* SpotLight = nullptr;
	UPROPERTY(Transient) UMaterialInstanceDynamic* BeamMID = nullptr;
};
