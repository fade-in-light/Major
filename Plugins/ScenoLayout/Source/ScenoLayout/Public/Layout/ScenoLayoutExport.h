// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Db/ScenoDatabase.h"
#include "Layout/ScenoSheet.h"

#include "Layout/ScenoLabelSheet.h"
#include "Vector/ScenoVecTypes.h"
#include "Vector/ScenoDrawing.h"

class FScenoDatabase;

/**
 * Export d'un dossier technique.
 *
 * Le PDF multi-pages assemble une page par feuille : viewports (primitives de l'etape 13
 * reprojetees dans le cadre), cartouches et legende. Les CSV sont en UTF-8 avec BOM et
 * separateur configurable (defaut ';', compatible Excel en locale francaise).
 */
namespace ScenoLayoutExport
{
	SCENOLAYOUT_API double MmToPoints(double Mm);

	/** Ecrit le patch CSV : Fixture, Type, Univers, Adresse, Footprint, Calque. */
	SCENOLAYOUT_API bool WriteCsvPatch(FScenoDatabase& Database, const FString& ProjectId,
		const FString& Path, TCHAR Separator, FString& OutError);

	/** Ecrit l'inventaire CSV : Type, Quantite, Prestataire, Taux journalier. */
	SCENOLAYOUT_API bool WriteCsvInventory(FScenoDatabase& Database, const FString& ProjectId,
		const FString& Path, TCHAR Separator, FString& OutError);

	/**
	 * Ecrit la liste de materiel agregee par type present en scene : quantite, puissance, poids,
	 * dimensions et informations d'inventaire (prestataire, taux).
	 */
	SCENOLAYOUT_API bool WriteCsvEquipment(FScenoDatabase& Database, const FString& ProjectId,
		const FString& Path, TCHAR Separator, FString& OutError);

	/**
	 * Lignes du listing complet (patch, inventaire, cablage) prefixees par fichier
	 * (`patch | Fixture;...`), sans fin de ligne : c'est l'instantane stocke dans les revisions
	 * et compare par `DiffRevisions`.
	 */
	SCENOLAYOUT_API void BuildListingLines(FScenoDatabase& Database, const FString& ProjectId,
		TCHAR Separator, TArray<FString>& OutLines);

	/** Ecrit le cablage CSV : De, Vers, Connecteur, Longueur, Notes. */
	SCENOLAYOUT_API bool WriteCsvCabling(FScenoDatabase& Database, const FString& ProjectId,
		const FString& Path, TCHAR Separator, FString& OutError);

	/**
	 * Ecrit la planche d'etiquettes des cables : une cellule par etiquette (repere en gros,
	 * depart, arrivee, connecteur, longueur), `CopiesPerCable` fois par cable.
	 * Les cables sans repere sont comptes dans `OutSummary` et ne sont pas imprimes.
	 */
	SCENOLAYOUT_API bool WriteLabelSheetPdf(FScenoDatabase& Database, const FString& ProjectId,
		const FString& Path, const FScenoLabelSheetOptions& Options,
		FScenoLabelSheetSummary& OutSummary, FString& OutError);

	/** Ce que la feuille de checklist contient : pages, items et etat au moment de l'impression. */
	struct SCENOLAYOUT_API FScenoChecklistPdfSummary
	{
		int32 PageCount = 0;
		int32 ItemCount = 0;
		int32 BlockingOpen = 0;
		bool bReady = false;
		bool bSealed = false;
	};

	/**
	 * Checklist de conformite (P2 de Docs/FieldUsages.md) : A4 portrait, items groupes par
	 * section avec leur etat et leur preuve, etat « pret a ouvrir », signature datee et
	 * nominative, et l'avertissement qui dit ce que le document est (aide a la decision) et ce
	 * qu'il n'est pas (une certification).
	 */
	SCENOLAYOUT_API bool WriteChecklistPdf(FScenoDatabase& Database, const FString& RunId,
		const FString& Path, FScenoChecklistPdfSummary& OutSummary, FString& OutError);

	/**
	 * Ecrit le dossier PDF multi-pages. Le resolvant fournit la vue 2D d'un viewport (etape 13) ;
	 * un viewport sans vue dessine seulement son cadre et son libelle.
	 */
	SCENOLAYOUT_API bool WriteDossierPdf(const FScenoSheetDocument& Document,
		TFunctionRef<const FScenoDrawingView*(const FGuid& DrawingViewId)> ResolveView,
		const FString& Path, FString& OutError);

	/** Libelle de revision (R01, R02, ...). */
	SCENOLAYOUT_API FString RevisionLabel(int32 Number);

	/**
	 * Remplit le cartouche depuis la base : nom du projet et date de l'export. L'appelant passe
	 * le libelle de revision (R01, R02...) et l'auteur ; un projet disparu laisse le cartouche
	 * inchange et retourne false.
	 */
	SCENOLAYOUT_API bool FillTitleBlock(FScenoDatabase& Database, const FString& ProjectId,
		const FString& Revision, FScenoTitleBlock& InOutTitleBlock, FString& OutError);
}
