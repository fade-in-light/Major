// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Photo/ScenoPhotometricProfile.h"

/**
 * Parseur IES LM-63 (1986, 1991, 1995, 2002).
 *
 * Gere les mots-cles `[TEST]`, `[MANUFAC]`, `[LUMINAIRE]`, `TILT=NONE` et `TILT=INCLUDE`.
 * Un `TILT=<fichier externe>` est refuse : les facteurs d'inclinaison ne sont pas dans le fichier.
 * Les intensites sont multipliees par le multiplicateur IES ; un flux negatif (donnees absolues)
 * est remplace par le flux integre de la distribution.
 */
class SCENOPHOTOMETRY_API FScenoIesParser
{
public:
	static bool ParseFile(const FString& FilePath, FScenoPhotometricProfile& OutProfile, FString& OutError);

	static bool ParseString(const FString& Text, const FString& SourceName,
		FScenoPhotometricProfile& OutProfile, FString& OutError);
};
