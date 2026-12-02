// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/**
 * Circuits electriques et puissance declaree par type (E16).
 *
 * La puissance n'est pas dans le GDTF de facon exploitable : elle est saisie par type, 0
 * signifiant « inconnue ». Le calcul de charge signale alors ces fixtures au lieu de les
 * compter pour zero watt.
 */
class SCENODATA_API FScenoPowerRepo
{
public:
	explicit FScenoPowerRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	bool Create(FScenoCircuit& InOutCircuit);
	bool Update(const FScenoCircuit& Circuit);
	bool GetById(const FString& Id, FScenoCircuit& OutCircuit);
	bool Delete(const FString& Id);
	int32 ListByProject(const FString& ProjectId, TArray<FScenoCircuit>& OutCircuits);

	/** Nombre de fixtures encore affectees : une suppression ne doit pas les laisser orphelines. */
	int32 CountFixtureUses(const FString& CircuitId);

	bool SetTypePower(const FString& TypeId, double Watts);
	/** Renvoie false si le type est absent ; OutWatts vaut alors 0. */
	bool GetTypePower(const FString& TypeId, double& OutWatts);

private:
	FScenoDatabase& Database;
};
