// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/**
 * Acces aux projets.
 *
 * `Create` remplit l'identifiant, les horodatages et la version de schema. `Delete` supprime le
 * projet et ses enfants (calques, fixtures, cables, inventaire) dans une seule transaction.
 */
class SCENODATA_API FScenoProjectRepo
{
public:
	explicit FScenoProjectRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	bool Create(FScenoProject& InOutProject);
	bool Update(const FScenoProject& Project);
	bool GetById(const FString& Id, FScenoProject& OutProject);
	bool Delete(const FString& Id);
	bool Exists(const FString& Id);
	TArray<FScenoProject> List();

private:
	FScenoDatabase& Database;
};
