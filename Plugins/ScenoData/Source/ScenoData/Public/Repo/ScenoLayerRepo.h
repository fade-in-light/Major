// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/** Acces aux calques d'un projet (ordre d'affichage, visibilite). */
class SCENODATA_API FScenoLayerRepo
{
public:
	explicit FScenoLayerRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	bool Create(FScenoLayer& InOutLayer);
	bool Update(const FScenoLayer& Layer);
	bool GetById(const FString& Id, FScenoLayer& OutLayer);
	bool Delete(const FString& Id);
	TArray<FScenoLayer> ListByProject(const FString& ProjectId);

private:
	FScenoDatabase& Database;
};
