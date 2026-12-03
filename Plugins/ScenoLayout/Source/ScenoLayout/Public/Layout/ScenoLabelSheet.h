// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Layout/ScenoSheet.h"
#include "Vector/ScenoVecTypes.h"

class FScenoDatabase;

/**
 * Planche d'etiquettes des cables (P1 de Docs/FieldUsages.md).
 *
 * Le repere d'un cable est attribue une fois (`ScenoCableLabels`) ; cette planche ne fait que
 * l'imprimer. Une etiquette porte le repere en gros et les deux extremites en clair, pour
 * pouvoir etre lue puis collee a l'extremite du cable sans consulter la fiche.
 *
 * Le format est volontairement simple et parametrable : une grille de cellules sur une feuille
 * du dossier (A4 portrait par defaut), deux exemplaires par cable (un par extremite), et des
 * traits de coupe optionnels. Rien n'est fige : les dimensions, le nombre de copies et le
 * nombre de colonnes se reglent dans `FScenoLabelSheetOptions`.
 */

/** Une etiquette a imprimer : le repere terrain d'un cable et ses deux extremites. */
struct SCENOLAYOUT_API FScenoCableLabel
{
	/** Repere terrain (`COU-001`), lu en base et jamais recalcule ici. */
	FString Label;

	/** Extremite de depart telle qu'imprimee (`PAR 64 3f2a1b0c`). */
	FString From;

	/** Extremite d'arrivee telle qu'imprimee. */
	FString To;

	FString Connector;

	double LengthM = 0.0;
};

/** Mise en page de la planche : papier, cellule et exemplaires par cable. */
struct SCENOLAYOUT_API FScenoLabelSheetOptions
{
	EScenoPaperSize Paper = EScenoPaperSize::A4;

	bool bLandscape = false;

	double MarginMm = 10.0;

	double LabelWidthMm = 87.0;

	double LabelHeightMm = 30.0;

	double GutterMm = 4.0;

	/** Deux exemplaires par defaut : un cable se repere a chaque extremite. */
	int32 CopiesPerCable = 2;

	/** Traits de coupe en pointilles autour de chaque etiquette. */
	bool bCutMarks = true;
};

/** Ce que la planche a imprime, et ce qu'elle a signale. */
struct SCENOLAYOUT_API FScenoLabelSheetSummary
{
	/** Cables lus en base. */
	int32 CableCount = 0;

	/** Cables sans repere : non imprimes (ils n'ont rien a montrer sur le terrain). */
	int32 UnlabeledCount = 0;

	/** Etiquettes posees sur la planche, exemplaires compris. */
	int32 LabelCount = 0;

	int32 PageCount = 0;

	int32 Columns = 0;

	int32 Rows = 0;

	TArray<FString> Warnings;
};

namespace ScenoLabelSheet
{
	/** Bande reservee en haut de chaque feuille (titre et pied de page) : 12 mm. */
	SCENOLAYOUT_API double HeaderBandMm();

	/** Lignes d'une etiquette : repere, depart, arrivee, connecteur et longueur. */
	SCENOLAYOUT_API void BuildCellLines(const FScenoCableLabel& Label, TArray<FString>& OutLines);

	/** `XLR5 - 12.5 m`, ou `? - 0.0 m` quand le connecteur n'est pas renseigne. */
	SCENOLAYOUT_API FString FormatDetail(const FScenoCableLabel& Label);

	/** Nom imprime d'une extremite : nom de type puis suffixe stable de l'identifiant. */
	SCENOLAYOUT_API FString EndpointName(const FString& FixtureId, const FString& TypeName);

	/** Grille qui tient reellement sur la feuille (au moins 1 x 1, jamais de debordement). */
	SCENOLAYOUT_API void ComputeGrid(const FScenoLabelSheetOptions& Options,
		int32& OutColumns, int32& OutRows);

	/** Nombre de feuilles pour ce nombre d'etiquettes (0 si aucune). */
	SCENOLAYOUT_API int32 ComputePageCount(int32 LabelCount, const FScenoLabelSheetOptions& Options);

	/**
	 * Lit les cables etiquetes du projet et resout leurs extremites (nom de type + suffixe).
	 * Les cables sans repere sont comptes et signales, jamais imprimes a blanc.
	 * @return false si aucun cable n'a de repere (rien a imprimer) ou si la base repond mal.
	 */
	SCENOLAYOUT_API bool Collect(FScenoDatabase& Database, const FString& ProjectId,
		const FScenoLabelSheetOptions& Options, TArray<FScenoCableLabel>& OutLabels,
		FScenoLabelSheetSummary& OutSummary, FString& OutError);
}
