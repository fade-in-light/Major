// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Laser/ScenoLaserShow.h"

/**
 * Parseur de shows ILDA (.ild).
 * Supporte les formats 0 (3D indexe), 1 (2D indexe), 4 (3D vrai couleur),
 * 5 (2D vrai couleur) et le format 2 (palette). Convertit en FScenoLaserShow.
 */
class SCENOCORE_API FScenoIldaParser
{
public:
	/** Parse un fichier ILDA en memoire. Retourne true si au moins une frame a ete lue. */
	static bool Parse(const TArray<uint8>& Data, FScenoLaserShow& OutShow, FString* OutError = nullptr);

	/** Parse depuis un chemin de fichier. */
	static bool ParseFile(const FString& FilePath, FScenoLaserShow& OutShow, FString* OutError = nullptr);

	/** Parse un CSV simple "x,y,r,g,b" (coordonnees galvo -1..1) en une frame unique. */
	static bool ParseCsv(const FString& CsvText, FScenoLaserShow& OutShow, FString* OutError = nullptr);
};