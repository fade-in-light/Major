// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Db/ScenoDatabase.h"
#include "Repo/ScenoDataTypes.h"

/**
 * Etat d'un projet ouvert (E05).
 *
 * Trois chemins coexistent volontairement :
 *  - `ArchivePath` : le `.sceno` enregistre (vide tant que le projet n'a jamais ete sauve) ;
 *  - `WorkingDatabasePath` : la base de travail ouverte par la session ;
 *  - `AssetsDirectory` : les assets extraits pour cette session.
 *
 * Le `.sceno` est un instantane : la session travaille sur sa propre copie et ne modifie
 * jamais l'archive avant un enregistrement explicite.
 */
class SCENODATA_API FScenoProjectContext
{
public:
	bool IsOpen() const { return Database.IsOpen(); }

	/** Ferme la base et efface les chemins. Ne touche pas aux fichiers. */
	void Close();

	/** Nom affichable : nom du projet, ou "Sans titre". */
	FString GetDisplayName() const;

	/** Titre de fenetre : "ScenoSuite — <nom>" suivi d'une etoile si modifie. */
	FString GetWindowTitle() const;

	FScenoDatabase Database;
	FScenoProject Project;

	FString ArchivePath;
	FString WorkingDatabasePath;
	FString AssetsDirectory;

	bool bDirty = false;
};
