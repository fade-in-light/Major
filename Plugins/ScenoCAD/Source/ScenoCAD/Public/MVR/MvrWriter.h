// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Model/ScenoFixtureTypes.h"

struct FScenoMvrScene;

class SCENOCAD_API FMvrWriter
{
public:
	/** Serialise une scene en XML MVR (chaine). */
	static FString WriteToString(const FScenoMvrScene& Scene);
};
