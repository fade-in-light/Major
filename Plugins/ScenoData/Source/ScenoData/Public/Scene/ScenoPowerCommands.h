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
 * Commandes d'energie (E16) : circuits et affectation des fixtures.
 *
 * Un circuit porte sa phase, sa tension, son disjoncteur et son cos phi. L'affectation d'une
 * fixture est une propriete de la fixture (colonne `circuit_id`), donc annulable comme le reste.
 */
class SCENODATA_API FScenoPowerCommands
{
public:
	FScenoPowerCommands(FScenoDatabase& InDatabase, FScenoChangeBus& InBus);

	void SetUndoStack(FScenoUndoStack* InUndoStack) { UndoStack = InUndoStack; }

	EScenoCommandStatus CreateCircuit(FScenoCircuit& InOutCircuit, EScenoChangeOrigin Origin,
		FString& OutError);
	EScenoCommandStatus RenameCircuit(const FString& CircuitId, const FString& Name,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetBreaker(const FString& CircuitId, double BreakerAmps,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetPhase(const FString& CircuitId, const FString& Phase,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus SetCosPhi(const FString& CircuitId, double CosPhi,
		EScenoChangeOrigin Origin, FString& OutError);
	/** Refuse un circuit encore charge : les fixtures deviendraient orphelines. */
	EScenoCommandStatus DeleteCircuit(const FString& CircuitId, EScenoChangeOrigin Origin,
		FString& OutError);

	EScenoCommandStatus AssignFixture(const FString& FixtureId, const FString& CircuitId,
		EScenoChangeOrigin Origin, FString& OutError);
	EScenoCommandStatus ClearFixture(const FString& FixtureId, EScenoChangeOrigin Origin,
		FString& OutError);

private:
	static bool Validate(const FScenoCircuit& Circuit, FString& OutError);
	void Record(const FScenoChangeSet& ChangeSet, EScenoChangeOrigin Origin);

	FScenoDatabase& Database;
	FScenoChangeBus& Bus;
	FScenoUndoStack* UndoStack = nullptr;
};
