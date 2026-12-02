// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Photo/ScenoPhotometricProfile.h"

/**
 * Parseur EULUMDAT (.ldt).
 *
 * Les intensites EULUMDAT sont exprimees en candelas par kilolumen : le parseur les convertit
 * en candelas absolues avec le flux total des lampes (`flux x n_lampes / 1000`), puis etend la
 * matrice compressee selon l'indicateur de symetrie (0 a 4).
 */
class SCENOPHOTOMETRY_API FScenoLdtParser
{
public:
	static bool ParseFile(const FString& FilePath, FScenoPhotometricProfile& OutProfile, FString& OutError);

	static bool ParseString(const FString& Text, const FString& SourceName,
		FScenoPhotometricProfile& OutProfile, FString& OutError);
};
