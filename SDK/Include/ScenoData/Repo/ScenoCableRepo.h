// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/** Acces au cablage : liaisons entre fixtures, connecteur, longueur, notes. */
class SCENODATA_API FScenoCableRepo
{
public:
	explicit FScenoCableRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	bool Create(FScenoCable& InOutCable);
	bool Update(const FScenoCable& Cable);
	bool GetById(const FString& Id, FScenoCable& OutCable);
	bool Delete(const FString& Id);
	int32 ListByProject(const FString& ProjectId, TArray<FScenoCable>& OutCables);

private:
	FScenoDatabase& Database;
};
