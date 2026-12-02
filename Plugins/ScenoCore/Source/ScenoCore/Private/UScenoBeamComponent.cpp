// Copyright Epic Games, Inc. All Rights Reserved.

#include "UScenoBeamComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ScenoUnits.h"

UScenoBeamComponent::UScenoBeamComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UScenoBeamComponent::OnRegister()
{
	Super::OnRegister();

	if (ConeMesh == nullptr)
	{
		ConeMesh = NewObject<UStaticMeshComponent>(this, TEXT("BeamCone"));
		ConeMesh->SetupAttachment(this);
		ConeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ConeMesh->SetCastShadow(false);

		// LoadObject (et non FObjectFinder) : OnRegister n'est pas un constructeur.
		if (UStaticMesh* ConeAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")))
		{
			ConeMesh->SetStaticMesh(ConeAsset);
		}

		// Materiau de base translucide (placeholder ; remplacer par M_ScenoBeam).
		if (UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultParticle.DefaultParticle")))
		{
			BeamMID = UMaterialInstanceDynamic::Create(BaseMat, this);
			ConeMesh->SetMaterial(0, BeamMID);
		}

		ConeMesh->RegisterComponent();
	}

	if (SpotLight == nullptr && bEnableRealLight)
	{
		SpotLight = NewObject<USpotLightComponent>(this, TEXT("BeamSpotLight"));
		SpotLight->SetupAttachment(this);
		SpotLight->SetIntensity(Optics.Candelas);
		SpotLight->SetLightColor(FLinearColor::White);
		SpotLight->SetOuterConeAngle(Optics.BeamAngleDeg * 0.5f);
		SpotLight->SetInnerConeAngle(Optics.BeamAngleDeg * 0.25f);
		SpotLight->RegisterComponent();
	}

	ApplyOptics();
}

void UScenoBeamComponent::SetHazeOpacity(float InOpacity)
{
	HazeOpacity = FMath::Clamp(InOpacity, 0.f, 1.f);
	if (BeamMID != nullptr)
	{
		BeamMID->SetScalarParameterValue(TEXT("HazeOpacity"), HazeOpacity);
	}
}

void UScenoBeamComponent::ApplyOptics()
{
	if (BeamMID != nullptr)
	{
		BeamMID->SetScalarParameterValue(TEXT("BeamAngle"), Optics.BeamAngleDeg);
		BeamMID->SetScalarParameterValue(TEXT("FieldAngle"), Optics.FieldAngleDeg);
		BeamMID->SetScalarParameterValue(TEXT("Zoom"), Optics.Zoom);
		BeamMID->SetScalarParameterValue(TEXT("Frost"), Optics.Frost);
		BeamMID->SetScalarParameterValue(TEXT("Iris"), Optics.Iris);
		BeamMID->SetScalarParameterValue(TEXT("PrismFacets"), Optics.PrismFacets);
		BeamMID->SetScalarParameterValue(TEXT("PrismRotation"), Optics.PrismRotation);
		BeamMID->SetScalarParameterValue(TEXT("Candelas"), Optics.Candelas);
		BeamMID->SetScalarParameterValue(TEXT("ColorTemperature"), Optics.ColorTemperature);
		BeamMID->SetVectorParameterValue(TEXT("Shutters"), Optics.Shutters);
		BeamMID->SetScalarParameterValue(TEXT("HazeOpacity"), HazeOpacity);
	}

	if (SpotLight != nullptr)
	{
		SpotLight->SetIntensity(Optics.Candelas);
		SpotLight->SetOuterConeAngle(Optics.BeamAngleDeg * 0.5f);
		SpotLight->SetInnerConeAngle(Optics.FieldAngleDeg * 0.5f);
		// FocusDistance est en metres metier : conversion a la frontiere Unreal.
		SpotLight->SetAttenuationRadius(ScenoUnits::ToUe(Optics.FocusDistance));
	}
}
