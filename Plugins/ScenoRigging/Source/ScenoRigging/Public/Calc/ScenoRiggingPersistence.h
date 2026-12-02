// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Calc/ScenoStructuralModel.h"

class FScenoDatabase;

/** Persistance JSON des structures de rigging dans la table d'etat du projet. */
namespace ScenoRiggingPersistence
{
	SCENORIGGING_API bool SaveStructure(FScenoDatabase& Database, const FString& ProjectId,
		const FString& StructureId, const FScenoStructure& Structure, FString& OutError);

	SCENORIGGING_API bool LoadStructure(FScenoDatabase& Database, const FString& StructureId,
		FScenoStructure& OutStructure, FString& OutError);

	SCENORIGGING_API int32 ListStructures(FScenoDatabase& Database, const FString& ProjectId,
		TArray<FString>& OutStructureIds);
}
