// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Vector/ScenoVecTypes.h"

/** Rectangle projete d'une boite (cm, plan de la vue) et sa profondeur le long de l'axe de visee. */
struct FScenoProjectedRect
{
	double MinU = 0.0;
	double MaxU = 0.0;
	double MinV = 0.0;
	double MaxV = 0.0;
	double Depth = 0.0;

	bool Contains(const FScenoVec2& Point) const
	{
		return Point.X >= MinU && Point.X <= MaxU && Point.Y >= MinV && Point.Y <= MaxV;
	}

	FScenoVec2 Center() const { return FScenoVec2((MinU + MaxU) * 0.5, (MinV + MaxV) * 0.5); }
};

/**
 * HLR simple (option « tri par profondeur + occlusion par silhouette » du cahier des charges).
 *
 * Les aretes de silhouette d'une boite sont decoupees en troncons ; un troncon est cache si son
 * milieu tombe dans le rectangle projete d'une boite plus proche. C'est exact pour des boites
 * alignees sur les axes (le cas de cette etape) et volontairement borne en cout : 4 aretes par
 * boite, `Samples` troncons par arete, aucune allocation par test.
 */
namespace ScenoHiddenLine
{
	void AddRectEdges(const FScenoProjectedRect& Rect, TArray<TPair<FScenoVec2, FScenoVec2>>& OutSegments);

	void AddVisibleEdges(const FScenoProjectedRect& Rect, const TArray<FScenoProjectedRect>& Occluders,
		int32 Samples, TArray<TPair<FScenoVec2, FScenoVec2>>& OutSegments);
}
