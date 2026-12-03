// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Export/ScenoSceneJson.h"

class FScenoDatabase;

/** Metadonnees d'un snapshot nomme, sans sa charge de scene. */
struct SCENODATA_API FScenoSnapshotInfo
{
	FString Id;
	FString ProjectId;
	FString Name;
	FString Path;
	int64 CreatedAt = 0;
	int32 Layers = 0;
	int32 Types = 0;
	int32 Fixtures = 0;
	int32 Circuits = 0;
	int32 Cables = 0;

	FDateTime GetDateTime() const { return FDateTime::FromUnixTimestamp(CreatedAt); }
};

/**
 * Snapshots de scene (`sceno.snapshot`, version 1).
 *
 * Un snapshot est un fichier JSON nomme dans `Saved/ScenoSnapshots/<project_id>/`. Il embarque
 * la scene canonique de `ScenoSceneJson` (calques, types, fixtures, circuits, cables) et ses
 * metadonnees. La restauration remplace ces entites dans une transaction SQLite : une erreur
 * annule tout, la scene courante reste intacte.
 */
namespace ScenoSnapshots
{
	SCENODATA_API const TCHAR* FormatName();
	constexpr int32 CurrentVersion = 1;

	SCENODATA_API FString GetDirectory(const FString& ProjectId);

	/** Cree un fichier nomme ; le nom vide devient « Snapshot ». */
	SCENODATA_API bool Create(FScenoDatabase& Database, const FString& ProjectId,
		const FString& Name, FScenoSnapshotInfo& OutInfo, FString& OutError);

	/** Liste les snapshots valides du projet, du plus recent au plus ancien. */
	SCENODATA_API int32 List(const FString& ProjectId, TArray<FScenoSnapshotInfo>& OutInfos,
		TArray<FString>& OutWarnings);

	SCENODATA_API bool Load(const FString& Path, FScenoSceneSnapshot& OutScene,
		FScenoSnapshotInfo& OutInfo, FString& OutError);

	/** Restaure un snapshot dans la base ouverte. Toute erreur annule la transaction. */
	SCENODATA_API bool Restore(FScenoDatabase& Database, const FString& ProjectId,
		const FString& Path, FString& OutError);

	SCENODATA_API bool DeleteFile(const FString& Path, FString& OutError);

	/** Comparaison lisible entre deux scenes deja chargees. */
	SCENODATA_API void Compare(const FScenoSceneSnapshot& Before, const FScenoSceneSnapshot& After,
		TArray<FString>& OutLines);

	/** Compare le snapshot au contenu actuel du projet. */
	SCENODATA_API bool CompareToCurrent(FScenoDatabase& Database, const FString& ProjectId,
		const FString& Path, TArray<FString>& OutLines, FString& OutError);
}
