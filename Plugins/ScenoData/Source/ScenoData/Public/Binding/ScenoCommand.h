// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"

class FScenoDatabase;
class FScenoChangeBus;
class FScenoUndoStack;

/** Resultat d'une commande metier. */
enum class EScenoCommandStatus : uint8
{
	Applied,
	/** Validation refusee : aucune ecriture. */
	Rejected,
	/** Revision perimee : aucune ecriture. */
	Conflict,
	NotFound,
	Error,
};

/**
 * Commandes metier des fixtures.
 *
 * Toute ecriture passe par ici : validation (univers 1..32, adresse 1..512, adresse libre),
 * ecriture avec verrou optimiste, publication d'un change set unique, empilement undo. Aucun
 * setter direct n'est expose aux vues.
 */
class SCENODATA_API FScenoFixtureCommands
{
public:
	FScenoFixtureCommands(FScenoDatabase& InDatabase, FScenoChangeBus& InBus);

	/** Optionnel : les commandes appliquees deviennent annulables. */
	void SetUndoStack(FScenoUndoStack* InUndoStack) { UndoStack = InUndoStack; }

	/**
	 * Change l'adresse DMX d'une fixture.
	 * @param ExpectedRevision revision lue par l'appelant ; -1 = la derniere connue (mono-utilisateur).
	 */
	EScenoCommandStatus SetAddress(const FString& FixtureId, int32 Universe, int32 Address,
		EScenoChangeOrigin Origin, FString& OutError, int32 ExpectedRevision = -1);

	/** Deplace une fixture (centimetres, repere Unreal). */
	EScenoCommandStatus Move(const FString& FixtureId, const FVector& Location,
		EScenoChangeOrigin Origin, FString& OutError, int32 ExpectedRevision = -1);

	/** Import en lot : une transaction, un seul change set agrege, annulable (suppression des lignes creees). */
	EScenoCommandStatus Import(TArray<FScenoFixture>& Fixtures, EScenoChangeOrigin Origin,
		FString& OutError);

	/**
	 * Renumerote tout le patch d'un projet (« patch auto » E11) : premier trou libre, univers
	 * croissants dans l'etendue demandee, footprint = celui du type (mode par defaut).
	 *
	 * Tout le projet est renumerote en **une seule transaction annulable** : un Ctrl+Z rend
	 * les adresses precedentes. Un patch existant deja en chevauchement est refuse (il faut
	 * d'abord le resoudre) ; sans place disponible, les fixtures concernees ne bougent pas.
	 */
	EScenoCommandStatus AutoPatch(const FString& ProjectId, int32 FirstUniverse, int32 LastUniverse,
		EScenoChangeOrigin Origin, FString& OutError);

private:
	EScenoCommandStatus Write(FScenoFixture& Fixture, TArray<FScenoFieldChange>&& Changes,
		EScenoChangeOrigin Origin, FString& OutError);

	FScenoDatabase& Database;
	FScenoChangeBus& Bus;
	FScenoFixtureRepo Fixtures;
	FScenoUndoStack* UndoStack = nullptr;
};
