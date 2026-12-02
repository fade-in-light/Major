// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FScenoDatabase;

/**
 * Plan de cablage en CSV (E16) : circuits avec leur charge, cables, chaines DMX.
 *
 * Un fichier lisible dans un tableur, avec le meme separateur et les memes regles
 * d'echappement que les autres exports (guillemets doubles, separateur echappe).
 */
namespace ScenoCablingCsv
{
	SCENODATA_API FString Build(FScenoDatabase& Database, const FString& ProjectId,
		TCHAR Separator = TCHAR(';'));
}
