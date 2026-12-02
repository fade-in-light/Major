// Copyright Epic Games, Inc. All Rights Reserved.

#include "UScenoShaderExampleExtension.h"

#include "FScenoShaderRegistry.h"
#include "Materials/MaterialInterface.h"

FName UScenoShaderExampleExtension::GetShaderId() const
{
	return FName(TEXT("ScenoExample.Optics"));
}

FString UScenoShaderExampleExtension::GetShaderSourcePath() const
{
	// Chemin virtuel du shader global fourni par ScenoRender.
	return TEXT("/Plugin/ScenoRender/Private/ScenoOptics.usf");
}

FName UScenoShaderExampleExtension::GetEntryPoint() const
{
	return FName(TEXT("ScenoConeMask"));
}

bool UScenoShaderExampleExtension::RegisterMaterial(UMaterialInterface* Material)
{
	if (Material == nullptr)
	{
		return false;
	}
	return FScenoShaderRegistry::Get().RegisterMaterial(GetMaterialId(), Material);
}
