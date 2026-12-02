// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UScenoCoreBlueprintLibrary.generated.h"

/**
 * API Blueprint du noyau Sceno : chargement et dechargement a chaud des extensions,
 * sans passer par une instance de jeu.
 */
UCLASS()
class SCENOCORE_API UScenoCoreBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Active une extension (et ses dependances). */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Core", meta = (DisplayName = "Load Sceno Extension"))
	static bool LoadScenoExtension(FName ExtensionId);

	/** Desactive une extension et retire ses services. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Core", meta = (DisplayName = "Unload Sceno Extension"))
	static bool UnloadScenoExtension(FName ExtensionId);

	UFUNCTION(BlueprintPure, Category = "Sceno|Core", meta = (DisplayName = "Get Loaded Sceno Extensions"))
	static TArray<FName> GetLoadedScenoExtensions();

	UFUNCTION(BlueprintPure, Category = "Sceno|Core", meta = (DisplayName = "Get Discovered Sceno Extensions"))
	static TArray<FName> GetDiscoveredScenoExtensions();

	UFUNCTION(BlueprintPure, Category = "Sceno|Core", meta = (DisplayName = "Is Sceno Extension Active"))
	static bool IsScenoExtensionActive(FName ExtensionId);
};
