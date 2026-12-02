// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MVR/MvrParser.h"

class FScenoDatabase;

struct FScenoMvrExportResult
{
	bool bSucceeded = false;
	FString Error;

	int32 Fixtures = 0;
	int32 Layers = 0;
	/** Problèmes non bloquants : type sans fiche, chevauchement de patch, fixture sans calque. */
	TArray<FString> Warnings;

	FString Summary() const;
};

/**
 * Export d'une scene vers MVR (E14).
 *
 * Lit la base du projet, construit une scene MVR et ecrit l'archive ZIP :
 * `GeneralSceneDescription.xml` en MVR 1.5 (matrices millimetriques, `GDTFSpec`,
 * `GDTFMode`, adresses DMX absolues).
 *
 * Ce qui est verifie avant d'ecrire, et seulement **signale** : un type absent de la
 * bibliotheque, un chevauchement de patch, une fixture sans calque. L'export reste possible :
 * un fichier incomplet mais lisible vaut mieux qu'un refus silencieux. Le detail est dans
 * `Warnings`, que l'appelant affiche.
 */
class SCENOCAD_API FScenoMvrExporter
{
public:
	explicit FScenoMvrExporter(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	/** Scene MVR sans ecriture (aperçu, tests). */
	FScenoMvrScene BuildScene(const FString& ProjectId, TArray<FString>& OutWarnings) const;

	FScenoMvrExportResult ExportProject(const FString& ProjectId, const FString& FilePath);

private:
	FScenoDatabase& Database;
};
