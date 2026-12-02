// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FScenoDatabase;

/**
 * Archive de projet `.sceno`.
 *
 * Un fichier `.sceno` est une archive ZIP (sans compression) contenant :
 *  - `project.db` : la base SQLite, apres checkpoint WAL (fichier principal complet) ;
 *  - `assets/<nom>` : les fichiers d'assets referencer par le projet (GDTF, meshes...).
 *
 * La restauration extrait la base, verifie `PRAGMA integrity_check` puis laisse l'appelant
 * l'ouvrir. Une archive dont le CRC ou l'integrite est invalide est refusee et le fichier
 * extrait est supprime.
 */
class SCENODATA_API FScenoProjectFile
{
public:
	/** Nom de l'entree contenant la base dans l'archive. */
	static const TCHAR* DatabaseEntry;

	/** Prefixe des entrees d'assets. */
	static const TCHAR* AssetsPrefix;

	/** Ecrit l'archive depuis une base ouverte et une liste de fichiers d'assets. */
	static bool Save(const FString& ArchivePath, FScenoDatabase& Database,
		const TArray<FString>& AssetPaths, FString& OutError);

	/** Extrait la base et les assets, puis verifie l'integrite de la base restauree. */
	static bool Load(const FString& ArchivePath, const FString& DatabasePath,
		const FString& AssetsDirectory, FString& OutError);

	/** Noms des entrees de l'archive (diagnostic). */
	static bool ListFiles(const FString& ArchivePath, TArray<FString>& OutNames, FString& OutError);
};
