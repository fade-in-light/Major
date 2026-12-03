// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/**
 * Instantane complet d'une scene, dans l'ordre du format JSON canonique.
 *
 * Les types embarquent leurs metadonnees mais pas le blob GDTF : un export de scene doit rester
 * lisible et diffusable, pas devenir une archive binaire. Le format est versionne et refuse
 * toute version inconnue a la relecture.
 */
struct SCENODATA_API FScenoSceneSnapshot
{
	FScenoProject Project;
	TArray<FScenoLayer> Layers;
	TArray<FScenoFixtureTypeRow> Types;
	TArray<FScenoFixture> Fixtures;
	TArray<FScenoCircuit> Circuits;
	TArray<FScenoCable> Cables;
};

/**
 * Export/import JSON de scene (`sceno.scene`, version 1).
 *
 * `BuildSnapshot` lit la base sans la modifier ; `ToJson` et `FromJson` sont purs et testables ;
 * `WriteFile`/`ReadFile` ajoutent seulement l'ecriture atomique et la lecture disque.
 * L'import dans SQLite n'est pas fait ici : T6 garantit qu'un export est relu fidelement, pas
 * qu'il remplace une base existante.
 */
namespace ScenoSceneJson
{
	SCENODATA_API const TCHAR* FormatName();
	constexpr int32 CurrentVersion = 1;

	SCENODATA_API bool BuildSnapshot(FScenoDatabase& Database, const FString& ProjectId,
		FScenoSceneSnapshot& OutSnapshot, FString& OutError);

	SCENODATA_API bool ToJson(const FScenoSceneSnapshot& Snapshot, FString& OutJson,
		FString& OutError);

	/** Relit un export et verifie le format, la version et les champs obligatoires. */
	SCENODATA_API bool FromJson(const FString& Json, FScenoSceneSnapshot& OutSnapshot,
		FString& OutError);

	SCENODATA_API bool WriteFile(FScenoDatabase& Database, const FString& ProjectId,
		const FString& Path, FString& OutError);

	SCENODATA_API bool ReadFile(const FString& Path, FScenoSceneSnapshot& OutSnapshot,
		FString& OutError);
}
