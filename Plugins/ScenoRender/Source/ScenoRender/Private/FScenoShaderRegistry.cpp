// Copyright Epic Games, Inc. All Rights Reserved.

#include "FScenoShaderRegistry.h"

#include "IScenoShaderExtension.h"
#include "Materials/MaterialInterface.h"

FScenoShaderRegistry& FScenoShaderRegistry::Get()
{
	static FScenoShaderRegistry Instance;
	return Instance;
}

bool FScenoShaderRegistry::RegisterExtension(IScenoShaderExtension* Extension)
{
	if (Extension == nullptr)
	{
		return false;
	}
	const FName Id = Extension->GetShaderId();
	if (Id.IsNone())
	{
		return false;
	}
	Extensions.Add(Id, Extension);
	return true;
}

void FScenoShaderRegistry::UnregisterExtension(IScenoShaderExtension* Extension)
{
	if (Extension == nullptr)
	{
		return;
	}
	const FName Id = Extension->GetShaderId();
	Extensions.Remove(Id);
}

IScenoShaderExtension* FScenoShaderRegistry::FindExtension(FName ShaderId) const
{
	IScenoShaderExtension* const* Found = Extensions.Find(ShaderId);
	return Found != nullptr ? *Found : nullptr;
}

bool FScenoShaderRegistry::RegisterMaterial(FName MaterialId, UMaterialInterface* Material)
{
	if (MaterialId.IsNone() || Material == nullptr)
	{
		return false;
	}
	Materials.Add(MaterialId, Material);
	return true;
}

UMaterialInterface* FScenoShaderRegistry::FindMaterial(FName MaterialId) const
{
	const TWeakObjectPtr<UMaterialInterface>* Found = Materials.Find(MaterialId);
	return Found != nullptr ? Found->Get() : nullptr;
}

void FScenoShaderRegistry::Reset()
{
	Extensions.Reset();
	Materials.Reset();
}
