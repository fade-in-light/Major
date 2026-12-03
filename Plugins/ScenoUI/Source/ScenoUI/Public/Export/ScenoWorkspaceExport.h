// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Layout/ScenoLabelSheet.h"
#include "Layout/ScenoSheet.h"

class FScenoDatabase;

/**
 * Export de l'onglet Export, sorti du widget pour pouvoir etre teste.
 *
 * Le panneau ne fait plus qu'assembler une demande (`FScenoExportRequest`), appeler `Run` et
 * afficher le resultat : fichiers ecrits, echecs, avertissements. Toute la logique (noms de
 * fichiers, feuille de secours du plan, planche d'etiquettes, avertissements) vit ici, donc
 * `Sceno.Workspace.Export` la couvre sans fenetre ni clic.
 */

/** Formats et reglages demandes par le panneau. */
struct SCENOUI_API FScenoExportRequest
{
	/** Dossier de sortie ; vide -> `Saved/ScenoExports`. Cree s'il n'existe pas. */
	FString Directory;

	/** Separateur des CSV (le panneau passe le premier caractere saisi). */
	TCHAR Separator = TEXT(';');

	bool bPdf = true;
	bool bJson = false;
	bool bEquipment = false;
	bool bPatch = false;
	bool bCabling = false;
	bool bLabels = false;

	/** Reglages de la planche : papier, exemplaires par cable, traits de coupe. */
	FScenoLabelSheetOptions LabelOptions;
};

/** Ce que l'export a ecrit, rate et signale. */
struct SCENOUI_API FScenoExportResult
{
	/** Dossier reellement utilise, resolu et cree (vide si le dossier a echoue). */
	FString Directory;

	TArray<FString> Written;
	TArray<FString> Errors;
	TArray<FString> Warnings;
};

namespace ScenoWorkspaceExport
{
	/**
	 * Ecrit les sorties demandees. `Document` fournit les feuilles du plan ; un document vide
	 * recoit une feuille A3 de secours et un cartouche, pour qu'un export reste possible.
	 *
	 * Un projet sans cable etiquete n'est **pas** un echec : la planche est signalee en
	 * avertissement, avec son motif.
	 *
	 * @return false si le dossier de sortie ne peut pas etre cree (aucun fichier ecrit).
	 */
	SCENOUI_API bool Run(FScenoDatabase& Database, const FString& ProjectId,
		const FScenoSheetDocument& Document, const FScenoExportRequest& Request,
		FScenoExportResult& OutResult, FString& OutError);
}
