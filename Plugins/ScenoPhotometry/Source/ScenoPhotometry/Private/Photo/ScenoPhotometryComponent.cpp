// Copyright Epic Games, Inc. All Rights Reserved.

#include "Photo/ScenoPhotometryComponent.h"

#include "UScenoBeamComponent.h"

UScenoPhotometryComponent::UScenoPhotometryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UScenoPhotometryComponent::OnRegister()
{
	Super::OnRegister();
	RefreshFromOptics();
}

void UScenoPhotometryComponent::BeginPlay()
{
	Super::BeginPlay();
	RefreshFromOptics();
}

void UScenoPhotometryComponent::RefreshFromOptics()
{
	BeamComponent = GetOwner() != nullptr
		? GetOwner()->FindComponentByClass<UScenoBeamComponent>() : nullptr;
	if (BeamComponent == nullptr)
	{
		return;
	}
	BuildProceduralProfile(*BeamComponent);
}

void UScenoPhotometryComponent::SetProfile(const FScenoPhotometricProfile& InProfile)
{
	Profile = InProfile;
	bUsingProceduralProfile = false;
}

FScenoPhotometricProfile UScenoPhotometryComponent::GetEffectiveProfile() const
{
	FString Error;
	if (!bForceProceduralProfile && Profile.VerticalAnglesDeg.Num() > 0 && Profile.IsValid(Error))
	{
		return Profile;
	}
	return ProceduralProfile;
}

bool UScenoPhotometryComponent::IsUsingProceduralProfile() const
{
	FString Error;
	return bForceProceduralProfile || Profile.VerticalAnglesDeg.Num() == 0 || !Profile.IsValid(Error);
}

void UScenoPhotometryComponent::BuildProceduralProfile(const UScenoBeamComponent& Beam)
{
	const float BeamHalf = FMath::Max(Beam.Optics.BeamAngleDeg * 0.5f, 0.5f);
	const float FieldHalf = FMath::Max(Beam.Optics.FieldAngleDeg * 0.5f, BeamHalf + 0.5f);

	ProceduralProfile = FScenoPhotometricProfile();
	ProceduralProfile.Name = FString::Printf(TEXT("%s (procedural)"), *Beam.GetName());
	ProceduralProfile.Manufacturer = TEXT("ScenoSuite");
	ProceduralProfile.ColorTemperatureK = Beam.Optics.ColorTemperature;
	ProceduralProfile.BeamAngleDeg = Beam.Optics.BeamAngleDeg;
	ProceduralProfile.FieldAngleDeg = Beam.Optics.FieldAngleDeg;
	ProceduralProfile.Symmetry = EScenoPhotoSymmetry::Rotational;

	ProceduralProfile.VerticalAnglesDeg = {
		0.f, BeamHalf * 0.5f, BeamHalf, FieldHalf * 0.75f, FieldHalf, 90.f };
	ProceduralProfile.HorizontalAnglesDeg = { 0.f };
	ProceduralProfile.Candela = {
		Beam.Optics.Candelas,
		Beam.Optics.Candelas * 0.75f,
		Beam.Optics.Candelas * 0.5f,
		Beam.Optics.Candelas * 0.18f,
		Beam.Optics.Candelas * 0.1f,
		0.f };
	ProceduralProfile.LuminousFluxLm = ProceduralProfile.EstimateFluxLm();
	ProceduralProfile.SourceFile = TEXT("procedural:optics");
	bUsingProceduralProfile = true;
}

FScenoPhotoSource UScenoPhotometryComponent::BuildPhotoSource() const
{
	FScenoPhotoSource Source;
	Source.Id = SourceId.IsEmpty()
		? (GetOwner() != nullptr ? GetOwner()->GetName() : GetName())
		: SourceId;
	Source.Profile = GetEffectiveProfile();
	Source.PositionCm = GetComponentLocation();
	Source.AimDirection = GetForwardVector();
	Source.UpDirection = GetRightVector();
	Source.Dimming = Dimming;
	Source.bEnabled = bEnabled;

	if (BeamComponent != nullptr)
	{
		// Approximation geometrique explicite : seul l'iris est une transmission optique
		// documentee ici. Le frost est traite comme une diffusion (perte lineaire plafonnee),
		// le gobo n'est pas evalue sans texture de masque.
		Source.IrisTransmission = FMath::Clamp(BeamComponent->Optics.Iris, 0.f, 1.f);
		Source.FrostTransmission = FMath::Clamp(1.f - 0.5f * BeamComponent->Optics.Frost, 0.f, 1.f);
		Source.GoboTransmission = 1.f;
	}
	return Source;
}
