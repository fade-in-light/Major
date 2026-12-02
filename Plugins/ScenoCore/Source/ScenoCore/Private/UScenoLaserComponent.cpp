// Copyright Epic Games, Inc. All Rights Reserved.

#include "UScenoLaserComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ScenoUnits.h"

UScenoLaserComponent::UScenoLaserComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// Sous-composants crees dans le constructeur : ceux crees dans OnRegister n'etaient
	// ni rendus ni serialises (ni cone de faisceau, ni points de show a l'ecran).
	BeamMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LaserBeam"));
	BeamMesh->SetupAttachment(this);
	BeamMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BeamMesh->SetCastShadow(false);
	BeamMesh->SetMobility(EComponentMobility::Movable);
	if (UStaticMesh* ConeAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")))
	{
		BeamMesh->SetStaticMesh(ConeAsset);
	}

	PointInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LaserPoints"));
	PointInstances->SetupAttachment(this);
	PointInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PointInstances->SetCastShadow(false);
	PointInstances->SetMobility(EComponentMobility::Movable);
	PointInstances->NumCustomDataFloats = 0;
	if (UStaticMesh* SphereAsset = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		PointInstances->SetStaticMesh(SphereAsset);
	}

	SpotLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("LaserSpotLight"));
	SpotLight->SetupAttachment(this);
	SpotLight->SetMobility(EComponentMobility::Movable);
	SpotLight->SetIntensityUnits(ELightUnits::Candelas);
}

void UScenoLaserComponent::OnRegister()
{
	Super::OnRegister();

	if (BeamMID == nullptr)
	{
		if (UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/DefaultParticle.DefaultParticle")))
		{
			BeamMID = UMaterialInstanceDynamic::Create(BaseMat, this);
			if (BeamMesh != nullptr)
			{
				BeamMesh->SetMaterial(0, BeamMID);
			}
		}
	}

	if (PointMID == nullptr)
	{
		if (UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			PointMID = UMaterialInstanceDynamic::Create(BaseMat, this);
			if (PointInstances != nullptr)
			{
				PointInstances->SetMaterial(0, PointMID);
			}
		}
	}

	ApplyLaser();
}

void UScenoLaserComponent::SetFrame(const FScenoLaserFrame& InFrame)
{
	CurrentFrame = InFrame;
	ApplyLaser();
}

void UScenoLaserComponent::SetShow(const FScenoLaserShow& InShow)
{
	Show = InShow;
	Player.SetShow(Show);
	ResetTimecodeStats();
}

void UScenoLaserComponent::ApplyTimecode(float TimeSeconds)
{
	Player.Seek(TimeSeconds);
	LastAppliedTimecode = TimeSeconds;

	const FScenoLaserFrame* Frame = Player.GetCurrentFrame();
	LastAppliedFrameIndex = Frame != nullptr ? Player.GetCurrentFrameIndex() : -1;
	++TimecodeApplyCount;

	if (Frame != nullptr)
	{
		SetFrame(*Frame);
	}
}

void UScenoLaserComponent::ResetTimecodeStats()
{
	LastAppliedTimecode = 0.f;
	LastAppliedFrameIndex = -1;
	TimecodeApplyCount = 0;
}

void UScenoLaserComponent::ApplyLaser()
{
	if (BeamMID != nullptr)
	{
		BeamMID->SetVectorParameterValue(TEXT("Color"), BeamColor);
		BeamMID->SetScalarParameterValue(TEXT("Power"), PowerWatts);
		BeamMID->SetScalarParameterValue(TEXT("Divergence"), DivergenceDeg);
	}

	if (PointMID != nullptr)
	{
		PointMID->SetVectorParameterValue(TEXT("Color"), BeamColor);
	}

	RebuildPoints();

	if (SpotLight != nullptr)
	{
		SpotLight->SetLightColor(BeamColor);
		SpotLight->SetIntensity(PowerWatts * 1000.f); // approximation cd
		SpotLight->SetOuterConeAngle(DivergenceDeg * 0.5f);
		SpotLight->SetInnerConeAngle(DivergenceDeg * 0.25f);
		SpotLight->SetVisibility(bEnableRealLight);
	}
}

void UScenoLaserComponent::RebuildPoints()
{
	if (PointInstances == nullptr)
	{
		return;
	}

	PointInstances->ClearInstances();
	RenderedPointCount = 0;

	// PointSizeCm vient du monde Unreal (cm) ; la sphere engine mesure 1 m.
	const float Scale = ScenoUnits::FromUe(PointSizeCm);
	for (const FScenoLaserPoint& Point : CurrentFrame.Points)
	{
		// Blanking : un point d'intensite nulle n'est pas dessine.
		if (Point.IsBlanked())
		{
			continue;
		}

		// Transform relatif au composant (bWorldSpace=false) : les 4 lasers dessinent
		// leur motif autour de leur propre position.
		const FVector Local = GalvoToWorld(Point.Galvo, ProjectionDistanceCm);
		PointInstances->AddInstance(FTransform(FRotator::ZeroRotator, Local, FVector(Scale)), false);
		++RenderedPointCount;
	}
}

FVector UScenoLaserComponent::GalvoToWorld(const FVector2D& Galvo, float DistanceCm)
{
	// Galvo (-1..1) -> direction dans le plan XY, a la distance donnee.
	const float X = FMath::Clamp(Galvo.X, -1.f, 1.f) * DistanceCm;
	const float Y = FMath::Clamp(Galvo.Y, -1.f, 1.f) * DistanceCm;
	return FVector(X, Y, 0.f);
}