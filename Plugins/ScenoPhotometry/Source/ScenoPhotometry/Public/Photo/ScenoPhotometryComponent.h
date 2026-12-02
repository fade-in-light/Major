// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Photo/ScenoPhotometry.h"
#include "ScenoPhotometryComponent.generated.h"

class UScenoBeamComponent;

/**
 * Pont entre un projecteur de scene et la photometrie.
 *
 * Le composant lit `UScenoBeamComponent::Optics` et produit un `FScenoPhotoSource` pret pour
 * `FScenoLuxMapper::Map`. Sans profil IES/LDT charge, il construit un profil procedural a partir
 * de l'angle de faisceau et des candelas : ce repli est explicite (`bUsingProceduralProfile`) et
 * ne doit pas etre confondu avec une mesure constructeur.
 */
UCLASS(ClassGroup = (Sceno), meta = (BlueprintSpawnableComponent))
class SCENOPHOTOMETRY_API UScenoPhotometryComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UScenoPhotometryComponent();

	/** Identifiant stable dans le projet (sinon nom de l'acteur). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Photometry")
	FString SourceId;

	/** Profil analyse (IES/LDT). Ignore si vide. */
	UPROPERTY(EditAnywhere, Category = "Sceno|Photometry")
	FScenoPhotometricProfile Profile;

	/** Force l'usage du profil procedural meme si Profile est renseigne. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Photometry")
	bool bForceProceduralProfile = false;

	/** Facteur de maintenance applique au calcul (0..1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Photometry", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaintenanceFactor = 0.8f;

	/** Intensite relative du projecteur (0..1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Photometry", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Dimming = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Photometry")
	bool bEnabled = true;

	/** Relit les optiques du composant de faisceau voisin et reconstruit le profil de repli. */
	void RefreshFromOptics();

	/** Installe un profil issu d'un fichier IES/LDT (ou d'un asset). */
	void SetProfile(const FScenoPhotometricProfile& InProfile);

	/** Profil effectivement utilise pour le calcul. */
	FScenoPhotometricProfile GetEffectiveProfile() const;

	/** Source placee dans la scene, orientation comprise. */
	FScenoPhotoSource BuildPhotoSource() const;

	UFUNCTION(BlueprintPure, Category = "Sceno|Photometry")
	bool IsUsingProceduralProfile() const;

protected:
	virtual void OnRegister() override;
	virtual void BeginPlay() override;

private:
	void BuildProceduralProfile(const UScenoBeamComponent& Beam);

	UPROPERTY(Transient)
	UScenoBeamComponent* BeamComponent = nullptr;

	UPROPERTY(Transient)
	FScenoPhotometricProfile ProceduralProfile;

	UPROPERTY(Transient)
	bool bUsingProceduralProfile = true;
};
