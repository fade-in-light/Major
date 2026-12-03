// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Calc/ScenoStructuralModel.h"

class FScenoDatabase;

/** Parametres de construction d'une structure de rigging depuis la scene. */
struct SCENORIGGING_API FScenoRiggingSceneSettings
{
	/** Section utilisee pour tous les ponts ; ses valeurs doivent venir d'une fiche constructeur. */
	FScenoTrussSection Section;

	/** Capacite de chaque palan (kg). 0 ou negatif = refus. */
	double HoistCapacityKg = 500.0;

	EScenoRiggingCategory Category = EScenoRiggingCategory::AerialTechnical;

	/** Charge uniforme admissible du pont (kg/m) ; 0 = non renseignee. */
	double TrussUniformCapacityKgPerM = 0.0;

	/** Charge ponctuelle admissible du pont (kg) ; 0 = non renseignee. */
	double TrussPointCapacityKg = 0.0;

	/** Identifiant de sauvegarde dans sceno_state. */
	FString StructureId = TEXT("scene");
};

/**
 * Construit des ponts isostatiques depuis les fixtures d'un projet.
 *
 * Un calque devient un pont : les fixtures sont projetees sur l'axe horizontal le plus long de
 * leur emprise, et chaque masse est placee a sa distance depuis l'appui A. Les deux points de
 * levage sont aux extremites, a l'altitude maximale du calque. Le poids est lu dans
 * `fixture_type.weight_kg` ; un poids absent ou un type introuvable fait echouer la construction
 * plutot que de sous-estimer la charge.
 *
 * Cette simplification ne modelise ni la largeur du pont, ni les charges transversales, ni les
 * structures hyperstatiques. Un ecart transversal important est signale dans `OutWarnings`.
 */
namespace ScenoRiggingScene
{
	/** Section d'exemple (sx30) : valeurs de demonstration, a remplacer par une fiche constructeur. */
	SCENORIGGING_API FScenoTrussSection MakeExampleSection();

	SCENORIGGING_API bool BuildFromProject(FScenoDatabase& Database, const FString& ProjectId,
		const FScenoRiggingSceneSettings& Settings, FScenoStructure& OutStructure,
		TArray<FString>& OutWarnings, FString& OutError);
}
