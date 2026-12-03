// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Scene/ScenoViewportGrid.h"
#include "Scene/ScenoViewportModel.h"

/**
 * Boite orientee minimale d'une fixture (T7).
 *
 * Le volume est pose sur le point d'ancrage de la fixture : `Center.Z = Position.Z + Height/2`.
 * Une fixture au sol repose donc sur Z=0, une fixture accrochee montre son volume au-dessus du
 * point d'accroche. Aucun mesh, aucune matiere : huit coins suffisent pour un rendu filaire.
 */
struct SCENODATA_API FScenoPreviewBox
{
	FVector Position = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	FVector Center = FVector::ZeroVector;
	double WidthCm = 0.0;
	double DepthCm = 0.0;
	double HeightCm = 0.0;
	/** 8 coins, ordre bas (0..3) puis haut (4..7), sens horaire vu de dessus. */
	TArray<FVector> Corners;
	FVector BoundsMin = FVector::ZeroVector;
	FVector BoundsMax = FVector::ZeroVector;
};

/** Boite projetee a l'ecran ; un coin derriere la camera garde une profondeur nulle. */
struct SCENODATA_API FScenoPreviewProjectedBox
{
	TArray<FVector2D> Corners;
	TArray<double> Depths;
	int32 VisibleCount = 0;
	FVector2D CenterScreen = FVector2D::ZeroVector;
	double CenterDistance = 0.0;
};

/**
 * Lot de volumes projetes, reutilise d'une image a l'autre (T12).
 *
 * Les tableaux gardent leur capacite : apres la premiere image, 300 volumes ne provoquent plus
 * aucune allocation. `AddBox` projette les huit coins sans boite temporaire et `End` trie des
 * indices, pas des structures de rendu. Le resultat est identique a `MakeBox` + `ProjectBox`.
 */
struct SCENODATA_API FScenoPreviewBatch
{
	/** Coin `boite * 8 + coin`, dans l'ordre de `MakeBox`. */
	TArray<FVector2D> CornerScreen;
	/** Profondeur du coin ; 0 = coin derriere la camera ou hors champ. */
	TArray<double> CornerDepth;
	TArray<FVector2D> CenterScreen;
	TArray<double> CenterDistance;
	/** Indices des boites visibles, du plus loin au plus pres. */
	TArray<int32> DrawOrder;
	int32 BoxCount = 0;

	/** Vide le lot en gardant la memoire allouee. */
	void Reset();

	/**
	 * Prepare `MaxBoxes` volumes pour une camera.
	 *
	 * La matrice de vue et la focale sont calculees ici, une seule fois pour toute l'image :
	 * c'est ce qui distingue le lot de `ProjectToScreen`, qui la reconstruit a chaque point.
	 */
	void Begin(const FScenoViewportCamera& Camera, const FVector2D& ViewportSize, double Fov,
		int32 MaxBoxes);

	/**
	 * Ajoute un volume.
	 * @return indice de la boite (`BoxCount` avant l'appel), ou `INDEX_NONE` si aucun coin n'est
	 *         visible. La boite reste dans les tableaux : son indice est stable.
	 */
	int32 AddBox(const FVector& Position, const FRotator& Rotation, double WidthCm,
		double DepthCm, double HeightCm, double FallbackSizeCm = 20.0);

	/** Trie `DrawOrder` du plus loin au plus pres (tri stable par indice). */
	void End();

private:
	ScenoViewport::FScenoScreenProjector Projector;
	FVector CameraLocation = FVector::ZeroVector;
};

namespace ScenoPreview
{
	constexpr int32 BoxCornerCount = 8;
	constexpr int32 BoxEdgeCount = 12;

	/**
	 * Construit un volume aux dimensions donnees. Une dimension nulle ou negative est remplacee
	 * par `FallbackSizeCm` (largeur/profondeur) ou 1,25 fois cette taille (hauteur).
	 */
	SCENODATA_API FScenoPreviewBox MakeBox(const FVector& Position, const FRotator& Rotation,
		double WidthCm, double DepthCm, double HeightCm, double FallbackSizeCm = 20.0);

	/** Arete d'une boite, indices dans `Corners`. */
	SCENODATA_API const TArray<FIntPoint>& GetBoxEdges();

	/** Projette les huit coins et calcule la distance du centre pour le tri en profondeur. */
	SCENODATA_API bool ProjectBox(const FScenoViewportCamera& Camera, const FVector2D& ViewportSize,
		double Fov, const FScenoPreviewBox& Box, FScenoPreviewProjectedBox& OutProjected);

	/** Distance de cadrage lisible pour une boite (au moins 200 cm). */
	SCENODATA_API double SuggestFocusDistance(const FScenoPreviewBox& Box);
}
