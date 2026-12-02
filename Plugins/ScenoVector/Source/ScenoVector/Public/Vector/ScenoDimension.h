// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Vector/ScenoProjection.h"
#include "Vector/ScenoVecTypes.h"

/**
 * Cotations automatiques : encombrement du contenu, plus (sur un plan) l'entraxe des deux premiers
 * axes de fixtures. Les cotes sont exprimees en metres reels, calculees depuis l'echelle.
 * @return nombre de cotations ajoutees.
 */
SCENOVECTOR_API int32 ScenoAddAutomaticDimensions(FScenoDrawingView& View, const FScenoScene& Scene,
	const FScenoProjectionSettings& Settings);

/**
 * Cotation manuelle entre deux points papier, avec decalage signe (mm).
 *
 * Semantique selon le type : lineaire = ancrages Start/End ; rayon = Start centre, End point du
 * cercle ; angulaire = Start sommet, End extremite du premier rayon, OffsetMm = ouverture en degres.
 */
SCENOVECTOR_API void ScenoAddManualDimension(FScenoDrawingView& View, const FScenoVec2& Start,
	const FScenoVec2& End, double OffsetMm, const FString& TextOverride = FString());

/**
 * Transforme les cotations en primitives (lignes d'attache, ligne de cote, traits obliques,
 * texte 2,5 mm). Idempotent : les primitives de cote precedentes sont remplacees.
 */
SCENOVECTOR_API void ScenoBuildDimensionPrimitives(FScenoDrawingView& View);
