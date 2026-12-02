// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/** Acces a l'inventaire : quantites, proprietaire, tarif journalier, etat du materiel. */
class SCENODATA_API FScenoInventoryRepo
{
public:
	explicit FScenoInventoryRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	bool Create(FScenoInventoryItem& InOutItem);
	bool Update(const FScenoInventoryItem& Item);
	bool GetById(const FString& Id, FScenoInventoryItem& OutItem);
	bool Delete(const FString& Id);
	int32 ListByProject(const FString& ProjectId, TArray<FScenoInventoryItem>& OutItems);

private:
	FScenoDatabase& Database;
};
