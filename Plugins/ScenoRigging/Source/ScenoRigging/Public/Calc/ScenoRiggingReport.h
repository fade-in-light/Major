// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Calc/ScenoStructuralModel.h"
#include "Calc/TrussSolver.h"

/**
 * Rapport de calcul de rigging (etape 15).
 *
 * `BuildLines` produit les lignes en texte ASCII (memes lignes pour le PDF et les tests),
 * `WritePdf` les imprime en Couriers sur A4 portrait, `WriteCsv` les separe par blocs
 * (`section`, `pont`, `levage`, `alerte`). Le rapport porte toujours l'avertissement
 * "outil d'aide a la decision, validation par bureau d'etudes".
 */
namespace ScenoRiggingReport
{
	SCENORIGGING_API const TCHAR* Disclaimer();

	/** Lignes du rapport (hypotheses, sections, travees, points de levage, alertes, recommandations). */
	SCENORIGGING_API void BuildLines(const FScenoStructure& Structure, const FScenoStructureResult& Result,
		const FString& ProjectName, TArray<FString>& OutLines);

	SCENORIGGING_API bool WritePdf(const FScenoStructure& Structure, const FScenoStructureResult& Result,
		const FString& ProjectName, const FString& Path, FString& OutError);

	SCENORIGGING_API bool WriteCsv(const FScenoStructure& Structure, const FScenoStructureResult& Result,
		const FString& Path, TCHAR Separator, FString& OutError);
}
