// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class IScenoShaderExtension;
class UMaterialInterface;

/**
 * Registre global des extensions shader/materiau.
 * Singleton simple, alimente par les plugins au demarrage.
 */
class SCENORENDER_API FScenoShaderRegistry
{
public:
	static FScenoShaderRegistry& Get();

	/** Enregistre une extension (le registre ne la possede pas). */
	bool RegisterExtension(IScenoShaderExtension* Extension);

	/** Desenregistre une extension. */
	void UnregisterExtension(IScenoShaderExtension* Extension);

	/** Recherche par identifiant de shader. */
	IScenoShaderExtension* FindExtension(FName ShaderId) const;

	/** Enregistre un materiau sous un identifiant. */
	bool RegisterMaterial(FName MaterialId, UMaterialInterface* Material);

	/** Recherche un materiau enregistre. */
	UMaterialInterface* FindMaterial(FName MaterialId) const;

	/** Nombre d'extensions enregistrees. */
	int32 NumExtensions() const { return Extensions.Num(); }

	/** Nombre de materiaux enregistres. */
	int32 NumMaterials() const { return Materials.Num(); }

	/** Vide le registre (tests / shutdown). */
	void Reset();

private:
	FScenoShaderRegistry() = default;

	TMap<FName, IScenoShaderExtension*> Extensions;
	TMap<FName, TWeakObjectPtr<UMaterialInterface>> Materials;
};
