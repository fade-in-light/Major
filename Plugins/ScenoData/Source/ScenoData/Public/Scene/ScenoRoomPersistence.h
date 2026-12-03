// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FScenoDatabase;
struct FScenoRoom;

/** Salle active d'un projet, conservee dans sceno_state sous l'identifiant stable room:active. */
namespace ScenoRoomPersistence
{
	SCENODATA_API bool SaveActive(FScenoDatabase& Database, const FString& ProjectId,
		const FScenoRoom& Room, FString& OutError);
	SCENODATA_API bool LoadActive(FScenoDatabase& Database, const FString& ProjectId,
		FScenoRoom& OutRoom, FString& OutError);
	SCENODATA_API bool DeleteActive(FScenoDatabase& Database, const FString& ProjectId,
		FString& OutError);
}
