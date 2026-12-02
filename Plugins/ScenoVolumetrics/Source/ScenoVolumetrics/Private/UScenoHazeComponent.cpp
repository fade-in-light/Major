// Copyright Epic Games, Inc. All Rights Reserved.

#include "UScenoHazeComponent.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "NiagaraComponent.h"
#include "UScenoBeamComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoHaze, Log, All);

UScenoHazeComponent::UScenoHazeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UScenoHazeComponent::BeginPlay()
{
	Super::BeginPlay();
	ApplySettings();
}

void UScenoHazeComponent::SetDensity(float InDensity)
{
	Settings.Density = FMath::Clamp(InDensity, 0.f, 1.f);
	ApplySettings();
}

void UScenoHazeComponent::SetWind(FVector InWind)
{
	Settings.WindVector = InWind;
	ApplySettings();
}

void UScenoHazeComponent::SetTurbulence(float InTurbulence)
{
	Settings.Turbulence = FMath::Clamp(InTurbulence, 0.f, 1.f);
	ApplySettings();
}

float UScenoHazeComponent::GetBeamOpacityScale() const
{
	// 0.15 a densite nulle, 1.0 a densite maximale : transition continue.
	return FMath::Lerp(0.15f, 1.f, Settings.Density);
}

void UScenoHazeComponent::ApplySettings()
{
	Settings.Sanitize();

	if (HeightFog != nullptr)
	{
		HeightFog->SetVolumetricFog(true);
		HeightFog->SetFogDensity(FMath::Lerp(0.005f, 0.12f, Settings.Density));
		HeightFog->SetVolumetricFogExtinctionScale(FMath::Lerp(0.05f, 1.5f, Settings.Density));
		HeightFog->SetVolumetricFogScatteringDistribution(Settings.Anisotropy);
		HeightFog->SetVolumetricFogAlbedo(Settings.HazeColor.ToFColor(true));
		HeightFog->SetVolumetricFogEmissive(FLinearColor::Black);
		HeightFog->SetVolumetricFogDistance(12000.f);
	}

	PushToNiagara();
}

void UScenoHazeComponent::PushToNiagara()
{
	if (HazeParticles == nullptr)
	{
		return;
	}

	// Debit reel de particules : la densite pilote l'emission du systeme Niagara.
	const float SpawnRate = FMath::Lerp(MinSpawnRate, MaxSpawnRate, Settings.Density);

	HazeParticles->SetVariableFloat(TEXT("User.SpawnRate"), SpawnRate);
	HazeParticles->SetVariableFloat(TEXT("User.Density"), Settings.Density);
	HazeParticles->SetVariableVec3(TEXT("User.WindVector"), Settings.WindVector);
	HazeParticles->SetVariableFloat(TEXT("User.Turbulence"), Settings.Turbulence);
	HazeParticles->SetVariableLinearColor(TEXT("User.Color"), Settings.HazeColor);
	HazeParticles->SetVariableInt(TEXT("User.PocketCount"), Settings.PocketCount);
}

void UScenoHazeComponent::ApplyToBeams(const TArray<UScenoBeamComponent*>& Beams)
{
	const float Opacity = GetBeamOpacityScale();
	for (UScenoBeamComponent* Beam : Beams)
	{
		if (Beam != nullptr)
		{
			Beam->SetHazeOpacity(Opacity);
		}
	}

	UE_LOG(LogScenoHaze, Verbose, TEXT("Haze applique a %d faisceaux (opacite %.3f)."),
		Beams.Num(), Opacity);
}
