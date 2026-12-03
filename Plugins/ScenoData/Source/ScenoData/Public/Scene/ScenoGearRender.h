// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Scene/ScenoGearMesh.h"
#include "Scene/ScenoViewportGrid.h"
#include "Scene/ScenoViewportModel.h"

/** Triangle deja projete, eclaire et pret a remplir. */
struct SCENODATA_API FScenoShadedTriangle
{
	FVector2D A = FVector2D::ZeroVector;
	FVector2D B = FVector2D::ZeroVector;
	FVector2D C = FVector2D::ZeroVector;

	/** Profondeur moyenne (cm) : sert au tri peintre entre triangles et entre fixtures. */
	double Depth = 0.0;

	FLinearColor Color = FLinearColor::White;
};

/** Reglages d'ombrage : lumiere directionnelle fixe, ambiance, repli filaire. */
struct SCENODATA_API FScenoGearRenderOptions
{
	FLinearColor BaseColor = FLinearColor(0.55f, 0.60f, 0.68f);

	/** Direction *vers* la lumiere, en monde (normalisee a l'usage). */
	FVector LightDirection = FVector(-0.35, -0.55, 0.80);

	/** Part de la couleur de base toujours visible, pour que le cote ombre reste lisible. */
	double Ambient = 0.28;

	/** Retire les faces tournees vers l'arriere : indispensable pour un volume ferme. */
	bool bBackfaceCull = true;

	/** Selection : la couleur tire vers le jaune sans masquer l'ombrage. */
	bool bHighlighted = false;
};

/**
 * Rendu des meshes de materiel.
 *
 * Tout est calcule ici, en donnees pures : projection, culling, ombrage plat et tri. L'hote du
 * viewport ne fait plus que remplir des triangles a l'ecran, ce qui rend la vue 3D verifiable
 * sans fenetre et sans GPU.
 */
namespace ScenoGearRender
{
	SCENODATA_API FScenoGearRenderOptions MakeOptions(const FLinearColor& BaseColor,
		bool bHighlighted);

	/**
	 * Projette un mesh pose dans le monde et **ajoute** ses triangles visibles a
	 * `OutTriangles` (aucun vidage : l'appelant accumule toutes les fixtures puis trie).
	 * @return nombre de triangles ajoutes.
	 */
	SCENODATA_API int32 Build(const FScenoGearMesh& Mesh, const FVector& Position,
		const FRotator& Rotation, const ScenoViewport::FScenoScreenProjector& Projector,
		const FScenoGearRenderOptions& Options, TArray<FScenoShadedTriangle>& OutTriangles);

	/** Variante qui construit le projecteur : pratique pour les tests et les outils. */
	SCENODATA_API int32 BuildForCamera(const FScenoGearMesh& Mesh, const FVector& Position,
		const FRotator& Rotation, const FScenoViewportCamera& Camera, const FVector2D& ViewportSize,
		double Fov, const FScenoGearRenderOptions& Options,
		TArray<FScenoShadedTriangle>& OutTriangles);

	/** Tri peintre : du plus loin au plus pres. */
	SCENODATA_API void SortBackToFront(TArray<FScenoShadedTriangle>& Triangles);
}
