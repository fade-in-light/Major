// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Vector/ScenoScene.h"
#include "Vector/ScenoVecTypes.h"

/** Parametres d'une vue orthographique. */
struct SCENOVECTOR_API FScenoProjectionSettings
{
	EScenoViewType Type = EScenoViewType::Plan;

	/** Plan : axe de visee (Z par defaut). Section : normale du plan de coupe. Elevation : axe lateral. */
	EScenoAxis Axis = EScenoAxis::Z;

	/** Position du plan de coupe le long de l'axe (cm), utilisee seulement par une section. */
	double OffsetCm = 0.0;

	/** Papier / monde : 0,02 = 1:50. */
	double Scale = 0.02;

	/** Marge papier autour du contenu (mm). */
	double MarginMm = 15.0;

	bool bRemoveHiddenLines = true;

	/** Troncons par arete pour le HLR (8 suffit a 1:50, 32 pour une coupe fine). */
	int32 HiddenLineSamples = 8;

	/** Segments papier plus courts que cette valeur (mm) sont supprimes. */
	double SimplifyToleranceMm = 0.1;
};

/** Fixture projetee : position papier du centre, orientation, symbole a inserer. */
struct SCENOVECTOR_API FScenoProjectedFixture
{
	FString Id;
	FScenoVec2 CenterMm;
	double YawDeg = 0.0;
	FString SymbolId;
	FString Label;
	bool bVisible = true;
	bool bStructure = false;
};

/** Genere une vue orthographique : projection, HLR, simplification, cotations automatiques. */
SCENOVECTOR_API bool ScenoProjectScene(const FScenoScene& Scene, const FScenoProjectionSettings& Settings,
	FScenoDrawingView& OutView, TArray<FScenoProjectedFixture>& OutFixtures, FString& OutError);

/** Titre papier de la vue (« Plan 1:50 », « Coupe Y=0 1:50 », « Elevation 1:50 »). */
SCENOVECTOR_API FString ScenoViewTitle(const FScenoProjectionSettings& Settings);

/** Echelle papier/monde -> texte (« 1:50 »). */
SCENOVECTOR_API FString ScenoScaleText(double Scale);
