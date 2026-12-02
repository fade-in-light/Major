// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Lecture du `ModesJson` d'un type (`[{"name":"Basic","footprint":16}, ...]`).
 *
 * Ecrit par `FScenoTypeLibrary` (E10), relu par le patch (E11) : une fixture portant le mode
 * `Extended` occupe 24 canaux, pas les 16 du mode par defaut. Scanner le texte suffit et
 * evite d'ajouter une dependance JSON a ScenoData pour deux champs.
 */
namespace ScenoTypeModes
{
	/** Footprint du mode nomme ; INDEX_NONE si le mode est absent ou le JSON illisible. */
	SCENODATA_API int32 FootprintForMode(const FString& ModesJson, const FString& ModeName);

	/** Footprint du premier mode declare ; INDEX_NONE si aucun mode. */
	SCENODATA_API int32 FirstFootprint(const FString& ModesJson);

	/** Nom du premier mode declare ; chaine vide si aucun. */
	SCENODATA_API FString FirstModeName(const FString& ModesJson);

	/** Nombre de modes declares. */
	SCENODATA_API int32 CountModes(const FString& ModesJson);

	/**
	 * Footprint a utiliser pour une fixture : mode porte par la fixture, sinon footprint du
	 * type (repli), sinon 0 (l'allocateur en fera 1 canal).
	 */
	SCENODATA_API int32 ResolveFootprint(const FString& ModesJson, const FString& ModeName,
		int32 TypeFootprint);
}
