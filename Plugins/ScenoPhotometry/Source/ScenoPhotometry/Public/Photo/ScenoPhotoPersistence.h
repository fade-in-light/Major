// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Photo/LuxMapper.h"
#include "Photo/ScenoPhotometricProfile.h"
#include "ScenoPhotoPersistence.generated.h"

class FScenoDatabase;

USTRUCT()
struct SCENOPHOTOMETRY_API FScenoPhotoProfileRecord
{
	GENERATED_BODY()

	UPROPERTY()
	FScenoPhotometricProfile Profile;

	UPROPERTY()
	FString FileName;

	UPROPERTY()
	int32 FormatVersion = 1;

	UPROPERTY()
	bool bHasSourceFile = false;
};

USTRUCT()
struct SCENOPHOTOMETRY_API FScenoPhotoResultRecord
{
	GENERATED_BODY()

	UPROPERTY()
	FScenoLuxGrid Grid;

	UPROPERTY()
	FScenoPhotometryPanel Panel;

	UPROPERTY()
	FString Csv;

	UPROPERTY()
	FString SourceId;

	UPROPERTY()
	int32 FormatVersion = 1;
};

/** Persistance des profils IES/LDT et des resultats de grille dans la table d'etat. */
namespace ScenoPhotoPersistence
{
	/** Conserve le fichier source octet pour octet et le profil deja analyse. */
	SCENOPHOTOMETRY_API bool SaveProfile(FScenoDatabase& Database, const FString& ProjectId,
		const FString& SourceId, const FString& FileName, const TArray<uint8>& SourceBytes,
		const FScenoPhotometricProfile& Profile, FString& OutError);

	SCENOPHOTOMETRY_API bool LoadProfile(FScenoDatabase& Database, const FString& SourceId,
		FScenoPhotometricProfile& OutProfile, FString& OutFileName, TArray<uint8>& OutSourceBytes,
		FString& OutError);

	SCENOPHOTOMETRY_API bool SaveResult(FScenoDatabase& Database, const FString& ProjectId,
		const FString& SourceId, const FScenoLuxGrid& Grid, const FScenoPhotometryPanel& Panel,
		const FString& Csv, FString& OutError);

	SCENOPHOTOMETRY_API bool LoadResult(FScenoDatabase& Database, const FString& SourceId,
		FScenoLuxGrid& OutGrid, FScenoPhotometryPanel& OutPanel, FString& OutCsv, FString& OutError);
}
