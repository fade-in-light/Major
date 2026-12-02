// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Lecture et ecriture d'archives ZIP sans compression (methode « store »).
 *
 * L'archive `.sceno` n'a pas besoin de compression (la base SQLite et les assets sont deja
 * compacts) et le moteur n'expose pas d'ecrivain ZIP disponible a la fois en jeu et en edition :
 * ce module ecrit donc les en-tetes ZIP lui-meme, CRC32 compris. Le format produit est un ZIP
 * standard (EOCD + repertoire central), lisible par n'importe quel outil.
 */
namespace ScenoZip
{
	struct FEntry
	{
		FString Name;
		TArray<uint8> Data;
	};

	bool Write(const FString& ArchivePath, const TArray<FEntry>& Entries, FString& OutError);

	bool Read(const FString& ArchivePath, TArray<FEntry>& OutEntries, FString& OutError);

	bool ListNames(const FString& ArchivePath, TArray<FString>& OutNames, FString& OutError);
}
