// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FScenoDatabase;

/**
 * Stockage cle/valeur du projet (migration 004).
 *
 * Les donnees qui ne sont pas des entites relationnelles (profil IES/LDT, grille de lux,
 * structure de rigging) sont conservees ici : un identifiant stable, un type, un blob et un
 * JSON de metadonnees. Le blob garde le fichier source octet pour octet ; le JSON porte les
 * champs structures et la version du format.
 */
struct SCENODATA_API FScenoStateRecord
{
	FString Id;
	FString ProjectId;
	FString Kind;
	FString MetaJson;
	TArray<uint8> Data;
	int64 UpdatedAt = 0;
};

class SCENODATA_API FScenoStateRepo
{
public:
	explicit FScenoStateRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	/** Insere ou remplace un enregistrement (meme id). */
	bool Save(const FString& Id, const FString& ProjectId, const FString& Kind,
		const FString& MetaJson, const TArray<uint8>& Data);

	bool Load(const FString& Id, FScenoStateRecord& OutRecord);

	/** Enregistrements d'un projet et d'un type, du plus recent au plus ancien. */
	int32 ListByKind(const FString& ProjectId, const FString& Kind,
		TArray<FScenoStateRecord>& OutRecords);

	bool Delete(const FString& Id);

private:
	static FScenoStateRecord Read(const class FSQLitePreparedStatement& Statement);

	FScenoDatabase& Database;
};
