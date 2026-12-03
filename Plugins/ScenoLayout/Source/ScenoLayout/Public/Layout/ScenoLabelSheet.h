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
 *
 * Aucun texte n'est dessine sans avoir ete mesure : les noms de types reels depassent souvent la
 * largeur d'une cellule, et un nom qui deborde sur l'etiquette voisine rend la planche fausse.
 * `TextWidthMm` donne la largeur avec les metriques de la police du PDF (Helvetica) ; le repere
 * retrecit pour tenir, les extremites passent sur deux lignes au plus, puis sont tronquees.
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

	double LabelHeightMm = 32.0;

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

	/** Etiquettes dont un texte a du etre tronque (nom de type trop long pour la cellule). */
	int32 TruncatedCount = 0;

	TArray<FString> Warnings;
};

/**
 * Metriques d'une cellule d'etiquette. Definies une fois ici : la collecte (qui compte les
 * textes tronques) et l'ecriture PDF mesurent avec les memes nombres, sinon la planche et le
 * compte rendu divergent.
 */
struct SCENOLAYOUT_API FScenoLabelCellMetrics
{
	/** Marge interieure gauche et droite : le texte n'approche jamais des pointilles. */
	double PaddingMm = 3.0;

	/** Hauteur de police des extremites, du connecteur et de la longueur. */
	double DetailSizeMm = 2.6;

	/** Hauteur de police du repere quand il tient dans la largeur. */
	double LabelSizeMm = 10.0;

	/** Plancher du repere : en dessous, il vaut mieux tronquer. */
	double MinLabelSizeMm = 5.0;

	/** Ligne de base du repere, depuis le haut de la cellule. */
	double LabelBaselineFromTopMm = 9.0;

	/** Ligne de base du premier detail, depuis le haut de la cellule. */
	double FirstDetailFromTopMm = 14.0;

	/** Ecart maximal entre deux lignes de detail (resserre si la cellule est pleine). */
	double MaxLineStepMm = 3.6;

	/** Garde sous la derniere ligne, meme repliee. */
	double BottomMarginMm = 3.5;
};

/** Un format de papier propose par la planche : le nom affiche et l'enum qui va avec. */
struct SCENOLAYOUT_API FScenoPaperChoice
{
	EScenoPaperSize Size = EScenoPaperSize::A4;

	const TCHAR* Name = TEXT("A4");
};

namespace ScenoLabelSheet
{
	/** Bande reservee en haut de chaque feuille (titre et pied de page) : 12 mm. */
	/**
	 * Formats proposes par l'onglet Export, du plus petit au plus grand. Une seule liste : le
	 * combo affiche `Name`, l'export lit `Size`, donc l'affichage et l'enum ne peuvent pas
	 * deriver l'un de l'autre.
	 */
	SCENOLAYOUT_API const TArray<FScenoPaperChoice>& PaperChoices();

	SCENOLAYOUT_API double HeaderBandMm();

	/** Metriques d'une cellule, partagees par la collecte et par l'ecriture PDF. */
	SCENOLAYOUT_API FScenoLabelCellMetrics CellMetrics();

	/** Largeur reellement disponible pour le texte dans une cellule de cette largeur. */
	SCENOLAYOUT_API double UsableWidthMm(double CellWidthMm);

	/** Lignes d'une etiquette : repere, depart, arrivee, connecteur et longueur. */
	SCENOLAYOUT_API void BuildCellLines(const FScenoCableLabel& Label, TArray<FString>& OutLines);

	/** `XLR5 - 12.5 m`, ou `? - 0.0 m` quand le connecteur n'est pas renseigne. */
	SCENOLAYOUT_API FString FormatDetail(const FScenoCableLabel& Label);

	/** Nom imprime d'une extremite : nom de type puis suffixe stable de l'identifiant. */
	SCENOLAYOUT_API FString EndpointName(const FString& FixtureId, const FString& TypeName);

	/** Largeur d'une ligne en millimetres, metriques Helvetica (police du PDF). */
	SCENOLAYOUT_API double TextWidthMm(const FString& Text, double HeightMm);

	/** Plus grande taille (au plus `PreferredMm`) qui tient dans `MaxWidthMm`, jamais sous `MinHeightMm`. */
	SCENOLAYOUT_API double FitFontSizeMm(const FString& Text, double MaxWidthMm,
		double PreferredMm, double MinHeightMm);

	/** `Text` raccourci avec `...` pour tenir dans la largeur ; inchange s'il tient deja. */
	SCENOLAYOUT_API FString FitText(const FString& Text, double MaxWidthMm, double HeightMm);

	/** Coupe aux espaces en `MaxLines` lignes au plus ; la derniere est tronquee si besoin. */
	SCENOLAYOUT_API void WrapText(const FString& Text, double MaxWidthMm, double HeightMm,
		int32 MaxLines, TArray<FString>& OutLines);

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
