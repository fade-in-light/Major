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
 * Commandes de cablage (E16) : tracer, rallonger, reequiper ou supprimer un cable.
 *
 * Un cable relie deux fixtures du meme projet par un connecteur. La longueur est mesuree sur
 * les positions quand elle n'est pas fournie : un plan de cablage faux de 3 m se paie en
 * tournee.
 */
class SCENODATA_API FScenoCableCommands
{
public:
	FScenoCableCommands(FScenoDatabase& InDatabase, FScenoChangeBus& InBus);

	void SetUndoStack(FScenoUndoStack* InUndoStack) { UndoStack = InUndoStack; }

	/** Cree un cable ; longueur 0 = mesuree entre les deux fixtures. */
	EScenoCommandStatus CreateCable(FScenoCable& InOutCable, EScenoChangeOrigin Origin,
		FString& OutError);
	EScenoCommandStatus SetLength(const FString& CableId, double LengthM,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetConnector(const FString& CableId, const FString& Connector,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetNotes(const FString& CableId, const FString& Notes,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus DeleteCable(const FString& CableId,
		EScenoChangeOrigin Origin, FString& OutError);

private:
	void Record(const FScenoChangeSet& ChangeSet, EScenoChangeOrigin Origin);

	FScenoDatabase& Database;
	FScenoChangeBus& Bus;
	FScenoUndoStack* UndoStack = nullptr;
};
