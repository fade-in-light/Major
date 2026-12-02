// Copyright Epic Games, Inc. All Rights Reserved.

#include "AScenoHazeActor.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "UScenoHazeComponent.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoHazeActor, Log, All);

namespace
{
	void SetCVarFloat(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByGameSetting);
		}
	}

	void SetCVarInt(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Value, ECVF_SetByGameSetting);
		}
	}
}

AScenoHazeActor::AScenoHazeActor()
{
	PrimaryActorTick.bCanEverTick = false;

	HeightFog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("HeightFog"));
	RootComponent = HeightFog;
	HeightFog->bEnableVolumetricFog = true;
	HeightFog->VolumetricFogScatteringDistribution = 0.6f;
	HeightFog->VolumetricFogExtinctionScale = 1.f;
	HeightFog->VolumetricFogDistance = 12000.f;
	HeightFog->SetFogDensity(0.02f);

	HazeParticles = CreateDefaultSubobject<UNiagaraComponent>(TEXT("HazeParticles"));
	HazeParticles->SetupAttachment(HeightFog);
	HazeParticles->bAutoActivate = true;

	Haze = CreateDefaultSubobject<UScenoHazeComponent>(TEXT("Haze"));
	Haze->HeightFog = HeightFog;
	Haze->HazeParticles = HazeParticles;
}

void AScenoHazeActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (Haze != nullptr)
	{
		Haze->HeightFog = HeightFog;
		Haze->HazeParticles = HazeParticles;
		Haze->ApplySettings();
	}

	ApplyQuality(Quality);
}

void AScenoHazeActor::BeginPlay()
{
	Super::BeginPlay();
	ResolveHazeSystem();
	if (Haze != nullptr)
	{
		Haze->ApplySettings();
	}
}

void AScenoHazeActor::ResolveHazeSystem()
{
	if (HazeParticles == nullptr)
	{
		return;
	}

	UNiagaraSystem* System = HazeSystem.IsNull() ? nullptr : HazeSystem.LoadSynchronous();
	if (System == nullptr)
	{
		// Fallback : le systeme livre avec le projet, s'il a ete cree dans l'editeur.
		static const FSoftObjectPath FallbackPath(TEXT("/Game/VFX/NS_ScenoHaze.NS_ScenoHaze"));
		System = Cast<UNiagaraSystem>(FallbackPath.TryLoad());
	}

	if (System != nullptr)
	{
		HazeParticles->SetAsset(System);
		HazeParticles->Activate(true);
		UE_LOG(LogScenoHazeActor, Log, TEXT("[ScenoHaze] systeme %s charge, instance=%d."),
			*System->GetName(), HazeParticles->GetSystemInstanceController().IsValid() ? 1 : 0);
	}
	else
	{
		HazeParticles->Deactivate();
		UE_LOG(LogScenoHazeActor, Warning,
			TEXT("[ScenoHaze] NS_ScenoHaze introuvable : brouillard volumetrique seul actif."));
	}
}

void AScenoHazeActor::ApplyQuality(EScenoVolumetricQuality InQuality)
{
	Quality = InQuality;

	switch (Quality)
	{
	case EScenoVolumetricQuality::Low:
		SetCVarInt(TEXT("r.VolumetricFog.GridPixelSize"), 32);
		SetCVarInt(TEXT("r.VolumetricFog.GridSizeZ"), 32);
		SetCVarInt(TEXT("r.Lumen.ScreenProbeGather.DownsampleFactor"), 32);
		if (Haze != nullptr)
		{
			Haze->Settings.PocketCount = 0;
			Haze->ApplySettings();
		}
		break;

	case EScenoVolumetricQuality::High:
		SetCVarInt(TEXT("r.VolumetricFog.GridPixelSize"), 8);
		SetCVarInt(TEXT("r.VolumetricFog.GridSizeZ"), 128);
		SetCVarInt(TEXT("r.Lumen.ScreenProbeGather.DownsampleFactor"), 16);
		if (Haze != nullptr)
		{
			Haze->Settings.PocketCount = 2000;
			Haze->ApplySettings();
		}
		break;

	case EScenoVolumetricQuality::Medium:
	default:
		SetCVarInt(TEXT("r.VolumetricFog.GridPixelSize"), 16);
		SetCVarInt(TEXT("r.VolumetricFog.GridSizeZ"), 64);
		SetCVarInt(TEXT("r.Lumen.ScreenProbeGather.DownsampleFactor"), 24);
		if (Haze != nullptr)
		{
			Haze->Settings.PocketCount = 400;
			Haze->ApplySettings();
		}
		break;
	}
}
