// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Modeles de materiel du viewport 3D, generes en code.
 *
 * Le viewport dessinait des aretes de boites (T7) : suffisant pour placer, faux pour lire une
 * salle. Ce module construit de vrais volumes par famille (pied, etrier, tete, optique), sans
 * aucun asset : le rendu reste testable sans fenetre, et un modele importe pourra prendre la
 * place du procede sans changer le rendu.
 *
 * Repere local d'un mesh : origine au point d'ancrage de la fixture, +X vers l'avant (l'optique),
 * +Y vers la droite, +Z vers le haut. Les dimensions viennent du type (`width_cm`, `depth_cm`,
 * `height_cm`) et l'echelle est appliquee a la construction.
 */

/** Famille de materiel, deduite de la categorie de la fiche technique. */
enum class EScenoGearKind : uint8
{
	/** Boite simple : repli quand la famille n'est pas connue. */
	Generic,
	MovingHead,
	Par,
	Strobe,
	WashBar,
	Profile,
};

struct SCENODATA_API FScenoGearVertex
{
	FVector Position = FVector::ZeroVector;

	/** Normale de la face a laquelle le sommet appartient (ombrage plat). */
	FVector Normal = FVector(0.0, 0.0, 1.0);
};

/** Mesh indexe pret a projeter : aucune dependance au rendu, aucun asset. */
struct SCENODATA_API FScenoGearMesh
{
	TArray<FScenoGearVertex> Vertices;
	TArray<int32> Indices;
	FBox Bounds = FBox(ForceInit);

	int32 TriangleCount() const { return Indices.Num() / 3; }

	bool IsValid() const { return Vertices.Num() > 0 && Indices.Num() % 3 == 0 && TriangleCount() > 0; }
};

/** Reglages de generation : segments des cylindres et petits details. */
struct SCENODATA_API FScenoGearOptions
{
	/** Segments d'un cercle (8 a 16 : au-dela, invisible a l'echelle d'une salle). */
	int32 Segments = 12;

	/** Optiques, etriers et poignees ; faux pour un niveau de detail eloigne. */
	bool bDetail = true;
};

namespace ScenoGear
{
	/** Famille deduite de la categorie de fiche (`Moving head`, `PAR`, `Strobe`...). */
	SCENODATA_API EScenoGearKind KindFromCategory(const FString& Category,
		const FString& TypeName = FString());

	SCENODATA_API FString KindName(EScenoGearKind Kind);

	/**
	 * Construit le mesh d'une famille aux dimensions du type (cm). Les dimensions nulles sont
	 * remplacees par un plancher de 4 cm : un type sans metadonnees reste dessinable.
	 */
	SCENODATA_API FScenoGearMesh MakeMesh(EScenoGearKind Kind, double WidthCm, double DepthCm,
		double HeightCm, const FScenoGearOptions& Options = FScenoGearOptions());
}
