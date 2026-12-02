// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "IScenoShaderExtension.h"
#include "UScenoShaderExampleExtension.generated.h"

/**
 * Extension d'exemple : declare un shader optique tiers et un materiau reactif.
 * Le materiau est enregistre sous "ScenoExample.ReactiveDemo".
 */
UCLASS()
class SCENOSHADEREXAMPLE_API UScenoShaderExampleExtension : public UObject, public IScenoShaderExtension
{
	GENERATED_BODY()

public:
	// IScenoShaderExtension
	virtual FName GetShaderId() const override;
	virtual FString GetShaderSourcePath() const override;
	virtual FName GetEntryPoint() const override;
	virtual bool RegisterMaterial(UMaterialInterface* Material) override;
	virtual int32 GetApiVersion() const override { return 1; }

	static FName GetMaterialId() { return FName(TEXT("ScenoExample.ReactiveDemo")); }
};
