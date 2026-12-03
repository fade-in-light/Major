// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Checklist/ScenoChecklist.h"

class FScenoDatabase;

/**
 * Persistance des checklists : une revision par ligne, items dans l'ordre de saisie.
 *
 * Une checklist signee est en lecture seule : `UpdateItem` charge d'abord la revision et refuse
 * d'ecrire dans une revision signee. La garantie est dans le depot, pas seulement dans l'UI, pour
 * qu'une commande oubliee ne puisse pas reecrire un document deja signe.
 */
class SCENODATA_API FScenoChecklistRepo
{
public:
	explicit FScenoChecklistRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	/** Ecrit la revision et ses items ; `InOutRun.Id` est genere s'il est vide. */
	bool Create(FScenoChecklistRun& InOutRun);

	bool Load(const FString& RunId, FScenoChecklistRun& OutRun);

	/** Revision la plus recente du projet (`revision` maximale). */
	bool LoadLatest(const FString& ProjectId, FScenoChecklistRun& OutRun);

	/** Met a jour un item (etat, note, auteur, date). Refuse une revision signee. */
	bool UpdateItem(FString& OutError, const FString& RunId, const FScenoChecklistItem& Item);

	/** Signature : refuse une revision deja signee. */
	bool SealRun(const FString& RunId, const FString& SealedBy, int64 SealedAt);

	/** Prochaine revision libre du projet (1 pour la premiere). */
	int32 NextRevision(const FString& ProjectId);

	/** Revisions du projet, de la plus recente a la plus ancienne. */
	int32 ListRuns(const FString& ProjectId, TArray<FString>& OutRunIds);

private:
	FScenoDatabase& Database;
};
