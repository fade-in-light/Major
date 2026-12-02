// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"
#include "Binding/ScenoCommand.h"
#include "Repo/ScenoDataTypes.h"

class FScenoChangeBus;
class FScenoDatabase;
class FScenoUndoStack;

/**
 * Commandes d'accessoires (E15) : bibliotheque et chargement sur une fixture.
 *
 * Meme contrat que le reste : validation, ecriture, **un** change set, **une** entree d'undo.
 *
 * Regles portees ici :
 *  - une transmission hors 0..1 ou un angle negatif est refuse, jamais borne en silence ;
 *  - un emplacement occupe ne se remplace pas : il faut d'abord le vider, sinon l'annulation
 *    ne pourrait pas rendre l'accessoire precedent ;
 *  - supprimer une fiche encore portee est refuse (sinon des emplacements pointeraient dans
 *    le vide).
 */
class SCENODATA_API FScenoAccessoryCommands
{
public:
	FScenoAccessoryCommands(FScenoDatabase& InDatabase, FScenoChangeBus& InBus);

	void SetUndoStack(FScenoUndoStack* InUndoStack) { UndoStack = InUndoStack; }

	EScenoCommandStatus CreateAccessory(FScenoAccessory& InOutAccessory,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus RenameAccessory(const FString& AccessoryId, const FString& Name,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetTransmission(const FString& AccessoryId, double Transmission,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetMiredShift(const FString& AccessoryId, double MiredShift,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetAngle(const FString& AccessoryId, double AngleDegrees,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus DeleteAccessory(const FString& AccessoryId,
		EScenoChangeOrigin Origin, FString& OutError);

	EScenoCommandStatus AssignToFixture(const FString& FixtureId, int32 Slot,
		const FString& AccessoryId, EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus ClearFixtureSlot(const FString& FixtureId, int32 Slot,
		EScenoChangeOrigin Origin, FString& OutError);

private:
	/** Validation commune a la creation et aux mises a jour. */
	static bool Validate(const FScenoAccessory& Accessory, FString& OutError);

	void Record(const FScenoChangeSet& ChangeSet, EScenoChangeOrigin Origin);

	FScenoDatabase& Database;
	FScenoChangeBus& Bus;
	FScenoUndoStack* UndoStack = nullptr;
};
