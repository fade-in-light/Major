// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "XmlFile.h"
#include "Model/ScenoFixtureTypes.h"
#include "Model/ScenoImportReport.h"

struct FScenoMvrLayer
{
	FName Name;
	TArray<FScenoFixtureInstance> Fixtures;
};

struct FScenoMvrScene
{
	TArray<FScenoMvrLayer> Layers;
};

class SCENOCAD_API FMvrParser
{
public:
	static bool ParseString(const FString& XmlString, FScenoMvrScene& OutScene, FString& OutError);
	static bool Parse(const FXmlFile& Xml, FScenoMvrScene& OutScene, FString& OutError);

	/** Import depuis un fichier (.mvr ZIP ou GeneralSceneDescription.xml). */
	static bool ImportFromFile(const FString& FilePath, FScenoMvrScene& OutScene, FScenoImportReport& OutReport);
};
