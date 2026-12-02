// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Model/ScenoFixtureTypes.h"
#include "Model/ScenoImportReport.h"

class FXmlFile;

/**
 * Parseur GDTF : lit description.xml et produit un FScenoFixtureType.
 */
class SCENOCAD_API FGdtfParser
{
public:
	/** Parse depuis un FXmlFile deja charge. Renvoie true si OK. */
	static bool Parse(const FXmlFile& Xml, FScenoFixtureType& OutType, FString& OutError);

	/** Parse depuis une chaine XML brute. */
	static bool ParseString(const FString& XmlString, FScenoFixtureType& OutType, FString& OutError);

	/** Import depuis un fichier (.gdtf ZIP ou description.xml). Remplit le rapport. */
	static bool ImportFromFile(const FString& FilePath, FScenoFixtureType& OutType, FScenoImportReport& OutReport);
};
