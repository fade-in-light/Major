// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Video/ScenoSurfaceQuad.h"

#include "UScenoVideoSurfaceComponent.generated.h"

class UTexture2D;

/**
 * Mapping video sur une surface scenique (mur LED, cyclo, sol).
 *
 * La surface est un quadrilatere en espace local. La calibration 4 points est statique : la
 * frame source est pre-deformee une fois par calibration (texture de la resolution native de
 * la surface), ce qui ne coute rien a l'affichage et reste exact quel que soit le contenu.
 * Chaque coin source (UV dans la frame) est place par l'assistant jusqu'a la mire ; l'erreur
 * de placement est mesuree et retournee.
 */
UCLASS(ClassGroup = (Sceno), meta = (BlueprintSpawnableComponent))
class SCENOCORE_API UScenoVideoSurfaceComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UScenoVideoSurfaceComponent();

	/** Resolution native de la surface (texture pre-deformee). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Video")
	FIntPoint SurfaceResolution = FIntPoint(512, 288);

	/** Fondu de bord (fraction de la dimension, 0 = pas de masque). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Video")
	float EdgeFeather = 0.f;

	/** Poids de cette source dans le melange (0 = surface eteinte). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Video")
	float BlendWeight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Video")
	FLinearColor BackgroundColor = FLinearColor::Black;

	/** Cle de persistance de la calibration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Video")
	FString MappingKey = TEXT("LedWall0");

	UFUNCTION(BlueprintCallable, Category = "Sceno|Video")
	void SetCorners(const TArray<FVector>& InCorners);

	UFUNCTION(BlueprintPure, Category = "Sceno|Video")
	TArray<FVector> GetCorners() const;

	/** Coin du contenu source (UV dans la frame) associe au coin de surface. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Video")
	void SetSourceUVCorner(int32 Index, FVector2D UV);

	UFUNCTION(BlueprintPure, Category = "Sceno|Video")
	FVector2D GetSourceUVCorner(int32 Index) const;

	/** Frame source BGRA (copiee) : reconstruit la texture pre-deformee. */
	void SetSourceFrame(const uint8* Bgra, int32 InWidth, int32 InHeight);

	/** Reconstruit la texture pre-deformee depuis la derniere frame source. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Video")
	void RebuildWarpedTexture();

	UFUNCTION(BlueprintPure, Category = "Sceno|Video")
	UTexture2D* GetWarpedTexture() const { return WarpedTexture; }

	/** Point monde -> UV de la surface (0..1). */
	UFUNCTION(BlueprintPure, Category = "Sceno|Video")
	FVector2D WorldToSurfaceUV(FVector WorldPoint) const;

	/**
	 * Calibration 4 points : place les coins affiches sur la mire.
	 * @return erreur maximale avant correction (cm), ou -1 si la mire est invalide.
	 */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Video")
	float CalibrateToMire(const TArray<FVector>& MireCorners);

	UFUNCTION(BlueprintPure, Category = "Sceno|Video")
	float GetLastCalibrationErrorCm() const { return LastCalibrationErrorCm; }

	UFUNCTION(BlueprintPure, Category = "Sceno|Video")
	float GetLastRebuildMs() const { return LastRebuildMs; }

	/** Erreur d'aller-retour point -> UV -> point sur les quatre coins (cm). */
	UFUNCTION(BlueprintPure, Category = "Sceno|Video")
	float GetRoundTripErrorCm() const { return Quad.GetRoundTripErrorCm(); }

	UFUNCTION(BlueprintCallable, Category = "Sceno|Video")
	bool SaveMapping();

	UFUNCTION(BlueprintCallable, Category = "Sceno|Video")
	bool LoadMapping();

	UFUNCTION(BlueprintPure, Category = "Sceno|Video")
	FString SerializeMapping() const;

	const FScenoSurfaceQuad& GetQuad() const { return Quad; }

	/** Derniere texture pre-deformee en CPU (BGRA), pour verification et export. */
	const TArray<uint8>& GetWarpedFrame() const { return WarpedFrame; }
	uint64 GetRebuildCount() const { return RebuildCount; }

private:
	bool DeserializeMapping(const FString& Value);
	void EnsureTexture();

	FScenoSurfaceQuad Quad;
	FVector2D SourceCorners[FScenoSurfaceQuad::NumCorners] = {
		FVector2D(0.0, 0.0), FVector2D(1.0, 0.0), FVector2D(1.0, 1.0), FVector2D(0.0, 1.0) };

	TArray<uint8> SourceFrame;
	int32 SourceWidth = 0;
	int32 SourceHeight = 0;

	TArray<uint8> WarpedFrame;
	UTexture2D* WarpedTexture = nullptr;

	float LastCalibrationErrorCm = 0.f;
	float LastRebuildMs = 0.f;
	uint64 RebuildCount = 0;
};
