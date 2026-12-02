// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Model/ScenoFixtureTypes.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/** Resultat d'import pour un fichier. */
struct SCENOCAD_API FScenoTypeImportItem
{
	FString File;
	FString TypeId;
	FString Name;
	FString Manufacturer;
	bool bCreated = false;
	bool bUpdated = false;
	bool bFailed = false;
	FString Detail;
};

/** Resultat d'un import de fichier ou de dossier. */
struct SCENOCAD_API FScenoTypeImportSummary
{
	TArray<FScenoTypeImportItem> Items;
	int32 Created = 0;
	int32 Updated = 0;
	int32 Failed = 0;

	bool HasFailures() const { return Failed > 0; }

	/** "3 crees, 1 mis a jour, 1 echec". */
	FString Describe() const;
};

/**
 * Catalogue de types de projecteurs (E10).
 *
 * Importe des fichiers `.gdtf` (ZIP contenant `description.xml`) ou un `description.xml`
 * brut, et les ecrit dans la table `fixture_type` du projet ouvert :
 *  - identite = fabricant + modele : un re-import met a jour la meme ligne, il ne cree pas
 *    de doublon (l'identifiant existant est conserve) ;
 *  - le fichier brut est stocke en blob (`GdtfBlob`), borne a 4 Mio ;
 *  - le footprint du type est celui de son **mode par defaut** (le premier du fichier) ;
 *  - un fichier corrompu produit une entree en echec avec le message du parseur, sans
 *    interrompre l'import des autres.
 *
 * Le module qui porte cette classe ne depend ni de Slate ni de l'editeur pour la logique ;
 * seule la lecture ZIP du parseur est editor-only.
 */
class SCENOCAD_API FScenoTypeLibrary
{
public:
	explicit FScenoTypeLibrary(FScenoDatabase& Database);

	FScenoTypeImportSummary ImportFile(const FString& FilePath);
	FScenoTypeImportSummary ImportDirectory(const FString& Directory, bool bRecursive = false);

	int32 List(TArray<FScenoFixtureTypeRow>& OutTypes);
	bool Find(const FString& Id, FScenoFixtureTypeRow& OutType);
	bool FindByManufacturerModel(const FString& Manufacturer, const FString& Model,
		FScenoFixtureTypeRow& OutType);
	bool Remove(const FString& Id);
	int32 Count();

	/** Identifiant stable derive de l'identite : `sceno-test.mh-1`. */
	static FString MakeTypeId(const FString& Manufacturer, const FString& Model);

	/** `[{"name":"Basic","footprint":16}]` ; les guillemets des noms sont neutralises. */
	static FString MakeModesJson(const TArray<FScenoDmxMode>& Modes);

	/** Footprint du mode par defaut (premier du fichier), 0 si aucun mode. */
	static int32 DefaultFootprint(const TArray<FScenoDmxMode>& Modes);

	/** Limite de taille du blob stocke en base. */
	static constexpr int32 MaxBlobBytes = 4 * 1024 * 1024;

private:
	FScenoDatabase& Database;
};
