// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "SQLiteDatabase.h"

class FScenoTransaction;

/**
 * Connexion a la base unifiee ScenoSuite (SQLite, mode WAL).
 *
 * Ouverture : journal_mode=WAL, synchronous=NORMAL, foreign_keys=ON, busy_timeout=5000 ms.
 * A l'ouverture, les migrations manquantes sont appliquees et une version de base superieure a
 * celle du logiciel fait echouer l'ouverture (message explicite, pas d'ecriture sur un schema
 * inconnu).
 *
 * Aucune requete SQL ne doit exister en dehors de `Private/Repo` et de `Private/Db` :
 * `GetHandle()` n'est la que pour ces deux dossiers.
 */
class SCENODATA_API FScenoDatabase
{
public:
	FScenoDatabase();
	~FScenoDatabase();

	FScenoDatabase(const FScenoDatabase&) = delete;
	FScenoDatabase& operator=(const FScenoDatabase&) = delete;

	/** Ouvre (ou cree) la base, applique les pragmas, migre et verifie l'integrite. */
	bool Open(const FString& InFilename, FString& OutError);

	/**
	 * Ouvre en s'arretant a `MigrateToVersion` : sert aux tests de migration et a la creation
	 * d'une base ancienne. Le chemin de production utilise `Open`.
	 */
	bool OpenAtVersion(const FString& InFilename, int32 MigrateToVersion, FString& OutError);

	void Close();

	bool IsOpen() const { return Database.IsValid(); }

	const FString& GetFilename() const { return Filename; }

	/** Version du schema effectivement presente dans la base (0 si aucune migration). */
	int32 GetSchemaVersion();

	/** Version attendue par ce binaire (nombre de migrations embarquees). */
	static int32 GetSoftwareSchemaVersion();

	/** Applique les migrations manquantes jusqu'a la version logiciel. */
	bool Migrate(FString& OutError) { return MigrateTo(GetSoftwareSchemaVersion(), OutError); }

	/** Applique les migrations jusqu'a `TargetVersion` (utilise par les tests v1 -> v2). */
	bool MigrateTo(int32 TargetVersion, FString& OutError);

	/** `PRAGMA integrity_check` : vrai si la base repond « ok ». */
	bool RunIntegrityCheck(FString& OutError);

	/** Force l'ecriture du journal WAL dans le fichier principal (sans effet hors WAL). */
	bool Checkpoint(FString& OutError);

	/**
	 * Copie coherente de la base vers un autre fichier (`VACUUM INTO`), base ouverte.
	 *
	 * Le SQLiteCore precompile du moteur ouvre le fichier de base en exclusif : on ne peut ni
	 * copier le fichier pendant qu'il est ouvert, ni le rouvrir dans une seconde connexion.
	 * `VACUUM INTO` produit une base compacte et coherente sans fermer la connexion.
	 */
	bool CreateSnapshot(const FString& TargetPath, FString& OutError);

	/** Valeur d'un pragma lisible (`journal_mode`, `synchronous`, `foreign_keys`...). */
	FString GetPragmaValue(const TCHAR* PragmaName);

	FString GetLastError() const { return Database.GetLastError(); }

	/** Reserve aux repositories (`Private/Repo`) et aux migrations (`Private/Db`). */
	FSQLiteDatabase& GetHandle() { return Database; }

private:
	bool ApplyPragmas(FString& OutError);
	bool OpenInternal(const FString& InFilename, int32 MigrateToVersion, FString& OutError);
	bool EnsureMigrationTable(FString& OutError);
	bool BackupBeforeMigration(int32 FromVersion, FString& OutError);

	FSQLiteDatabase Database;
	FString Filename;
};
