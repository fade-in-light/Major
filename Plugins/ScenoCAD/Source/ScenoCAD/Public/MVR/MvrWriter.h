// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Model/ScenoFixtureTypes.h"

struct FScenoMvrScene;

class SCENOCAD_API FMvrWriter
{
public:
	/**
	 * Serialise une scene en XML MVR 1.5 : matrice millimetrique, `GDTFSpec`/`GDTFMode` en
	 * elements, adresse DMX absolue sous `<Addresses>`, `FixtureID`, `uuid`.
	 */
	static FString WriteToString(const FScenoMvrScene& Scene);

	/** Ecrit l'archive `.mvr` (ZIP contenant `GeneralSceneDescription.xml`). Editeur uniquement. */
	static bool WriteToFile(const FScenoMvrScene& Scene, const FString& FilePath, FString& OutError);
};
