// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Validation/ScenoValidation.h"

/**
 * Checklists de conformite (P2 de Docs/FieldUsages.md).
 *
 * Ce que ce module porte, et ce qu'il ne porte pas :
 * - il porte le **mecanisme** : sections, items, caractere bloquant, etat avec auteur et date,
 *   items alimentes par les cinq regles de validation existantes, verrouillage apres signature,
 *   etat « pret a ouvrir » et PDF date et nominatif ;
 * - il **n'invente pas** de contenu reglementaire : le modele livre ne contient que les regles
 *   automatiques deja ecrites. Les items metier sont saisis par l'equipe, apres validation par
 *   un professionnel (decision demandee dans Docs/FieldUsages.md §10).
 *
 * Un item bloquant qui n'est ni conforme ni sans objet empeche la signature : c'est le critere
 * de succes de la note de cadrage, pas une option.
 */

enum class EScenoChecklistItemState : uint8
{
	/** Pas encore traite. */
	Todo,
	/** Fait, conforme. */
	Pass,
	/** Fait, non conforme. */
	Fail,
	/** Sans objet pour cette salle ou ce montage. */
	NotApplicable,
};

/** Texte stable pour l'UI et les rapports. */
SCENODATA_API const TCHAR* ScenoChecklistStateToString(EScenoChecklistItemState State);

/** Case a imprimer : `[ ]`, `[x]`, `[!]`, `[-]`. */
SCENODATA_API const TCHAR* ScenoChecklistStateToGlyph(EScenoChecklistItemState State);

/** Une ligne de checklist : un controle, son etat et sa preuve. */
struct SCENODATA_API FScenoChecklistItem
{
	FString Id;

	int32 Position = 0;

	FString Section;

	FString Label;

	/** Regle de validation qui alimente l'item ; vide = item saisi a la main. */
	FString RuleId;

	/** Un item bloquant non resolu interdit la signature. */
	bool bBlocking = true;

	EScenoChecklistItemState State = EScenoChecklistItemState::Todo;

	/** Preuve ou constat : obligatoire pour declarer conforme un item bloquant. */
	FString Note;

	FString Author;

	int64 UpdatedAt = 0;

	bool IsAutomatic() const { return !RuleId.IsEmpty(); }
};

/** Une revision de checklist : un document date, nominatif, signable une fois. */
struct SCENODATA_API FScenoChecklistRun
{
	FString Id;

	FString ProjectId;

	int32 Revision = 1;

	FString Title;

	/** Redacteur de la revision. */
	FString Author;

	int64 CreatedAt = 0;

	/** Signature : date et nom, ou 0 / vide tant que la checklist est un brouillon. */
	int64 SealedAt = 0;
	FString SealedBy;

	FString Note;

	TArray<FScenoChecklistItem> Items;

	bool IsSealed() const { return SealedAt > 0 && !SealedBy.IsEmpty(); }
};

/** Etat « pret a ouvrir » : aucun item bloquant ouvert ni non conforme. */
struct SCENODATA_API FScenoChecklistStatus
{
	bool bReady = false;

	int32 Total = 0;
	int32 Passed = 0;
	int32 Failed = 0;
	int32 Open = 0;
	int32 NotApplicable = 0;

	int32 Blocking = 0;
	/** Items bloquants a faire ou non conformes : ce qui interdit de declarer « pret ». */
	int32 BlockingOpen = 0;

	/** Motif lisible de chaque blocage (`Label : etat`). */
	TArray<FString> Blockers;
};

namespace ScenoChecklist
{
	/**
	 * Modele vierge : un item par regle de validation par defaut, dans la section
	 * « Controles automatiques », bloquant si la regle n'est pas de simple information.
	 */
	SCENODATA_API FScenoChecklistRun MakeRun(const FString& ProjectId, const FString& Title,
		const FString& Author, int64 NowUnix);

	/** Ajoute un item saisi a la main ; refuse un libelle vide ou une checklist signee. */
	SCENODATA_API bool AddManualItem(FScenoChecklistRun& Run, const FString& Section,
		const FString& Label, bool bBlocking, FString& OutError);

	/**
	 * Change l'etat d'un item ; refuse une checklist signee. Declarer « conforme » un item
	 * bloquant exige une note : sur un controle critique, une case ne prouve rien.
	 */
	SCENODATA_API bool SetItemState(FScenoChecklistRun& Run, const FString& ItemId,
		EScenoChecklistItemState State, const FString& Author, const FString& Note,
		int64 NowUnix, FString& OutError);

	/**
	 * Reporte les alertes de validation sur les items automatiques : une regle qui alerte met
	 * son item en `Fail` avec le compte d'alertes, une regle muette le met en `Pass`. Les items
	 * « sans objet » et les checklists signees ne bougent pas.
	 */
	SCENODATA_API void ApplyValidation(FScenoChecklistRun& Run,
		const TArray<FScenoValidationIssue>& Issues, const FString& Author, int64 NowUnix);

	SCENODATA_API FScenoChecklistStatus Evaluate(const FScenoChecklistRun& Run);

	/**
	 * Signe la checklist : reporte d'abord les alertes de validation, puis refuse si un item
	 * bloquant reste a faire ou non conforme, ou si le signataire est vide.
	 */
	SCENODATA_API bool Seal(FScenoChecklistRun& Run, const TArray<FScenoValidationIssue>& Issues,
		const FString& SealedBy, int64 NowUnix, FString& OutError);
}
