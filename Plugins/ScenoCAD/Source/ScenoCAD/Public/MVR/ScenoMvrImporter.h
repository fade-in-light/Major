// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "MVR/MvrParser.h"

class FScenoChangeBus;
class FScenoDatabase;
class FScenoUndoStack;

struct FScenoMvrImportOptions
{
	/** Projet cible (obligatoire). */
	FString ProjectId;

	/** Calque utilise si le MVR n'en declare aucun. */
	FString DefaultLayerName = TEXT("Import MVR");

	/** Cree un type « inconnu » pour les fixtures dont le GDTF n'est pas en bibliotheque. */
	bool bCreatePlaceholderType = true;

	/** Correspondance explicite gdtfSpec (ou nom de fichier) -> identifiant de type interne. */
	TMap<FString, FString> TypeIdOverride;
};

struct SCENOCAD_API FScenoMvrImportResult
{
	bool bSucceeded = false;
	FString Error;

	/** Fixtures presentes dans le fichier. */
	int32 FixturesFound = 0;
	/** Fixtures ecrites en base. */
	int32 Imported = 0;
	/** Fixtures deja presentes (re-import) : rien n'est ecrase. */
	int32 Skipped = 0;
	/** Fixtures rattachees au type de remplacement. */
	int32 UnknownTypes = 0;
	/** Specs GDTF introuvables, telles qu'elles figurent dans le fichier. */
	TArray<FString> UnknownTypeSpecs;
	/** Calques crees par cet import. */
	TArray<FString> CreatedLayers;
	/** Calques reutilises (meme nom dans le projet). */
	TArray<FString> ReusedLayers;
	/** Durée de l'import en millisecondes. */
	double DurationMs = 0.0;

	static const TCHAR* PlaceholderTypeId() { return TEXT("type.inconnu"); }

	/** Resume d'une ligne, journaux et dialogues. */
	FString Summary() const;
};

/**
 * Import d'une scene MVR (E13).
 *
 * Chemin : `FMvrParser` (ZIP + GeneralSceneDescription.xml) -> resolution des types GDTF ->
 * creation des calques manquants -> ecriture des fixtures via `FScenoFixtureCommands::Import`.
 *
 * Regles :
 *  - **rien n'est perdu en silence** : toute fixture non ecrite est comptee (`Skipped`) et toute
 *    spec inconnue est listée ;
 *  - un type inconnu ne bloque pas l'import : la fixture est posee sur `type.inconnu` (1 canal)
 *    pour rester visible et patchable ;
 *  - un re-import ne duplique pas : les identifiants deja presents sont ignores ;
 *  - l'import entier est **une** entree d'undo (composite) : calques et fixtures reviennent
 *    ensemble.
 */
class SCENOCAD_API FScenoMvrImporter
{
public:
	FScenoMvrImporter(FScenoDatabase& InDatabase, FScenoChangeBus& InBus);

	/** Undo optionnel : l'import devient annulable d'un seul geste. */
	void SetUndoStack(FScenoUndoStack* InUndoStack) { UndoStack = InUndoStack; }

	FScenoMvrImportResult ImportFile(const FString& FilePath, const FScenoMvrImportOptions& Options);

	/** Variante deja parsee (tests, apercu avant ecriture). */
	FScenoMvrImportResult ImportScene(const FScenoMvrScene& Scene, const FScenoMvrImportOptions& Options);

private:
	FScenoDatabase& Database;
	FScenoChangeBus& Bus;
	FScenoUndoStack* UndoStack = nullptr;
};
