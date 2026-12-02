// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Vector/ScenoScene.h"
#include "Vector/ScenoVecTypes.h"
#include "ScenoLegend.generated.h"

class FScenoDatabase;

/** Symbole utilise dans les vues d'une feuille, avec sa signification et son nombre d'occurrences. */
USTRUCT()
struct SCENOLAYOUT_API FScenoLegendSymbol
{
	GENERATED_BODY()

	UPROPERTY()
	FString SymbolId;

	UPROPERTY()
	FString Meaning;

	UPROPERTY()
	int32 Count = 0;
};

/** Fixture du patch, telle qu'imprimee dans la legende (univers, adresse, type, calque). */
USTRUCT()
struct SCENOLAYOUT_API FScenoLegendFixture
{
	GENERATED_BODY()

	UPROPERTY()
	FString FixtureId;

	UPROPERTY()
	FString TypeName;

	UPROPERTY()
	FString LayerName;

	UPROPERTY()
	int32 Universe = 1;

	UPROPERTY()
	int32 Address = 1;

	UPROPERTY()
	int32 Footprint = 0;
};

/**
 * Legende automatique d'une feuille : symboles utilises (avec signification) et fixtures du patch
 * (univers, adresse, type, calque). `bEnabled` la fait dessiner dans le dossier PDF a
 * `RectMinMm` / `RectSizeMm` ; le filtrage par calque se fait a la construction.
 */
USTRUCT()
struct SCENOLAYOUT_API FScenoLegend
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FScenoLegendSymbol> Symbols;

	UPROPERTY()
	TArray<FScenoLegendFixture> Fixtures;

	UPROPERTY()
	FScenoVec2 RectMinMm = FScenoVec2(10.0, 10.0);

	UPROPERTY()
	FScenoVec2 RectSizeMm = FScenoVec2(380.0, 140.0);

	UPROPERTY()
	bool bDrawSymbols = true;

	UPROPERTY()
	bool bDrawFixtures = true;

	UPROPERTY()
	bool bEnabled = false;

	bool IsValid() const { return RectSizeMm.X > 0.0 && RectSizeMm.Y > 0.0; }
};

namespace ScenoLegendBuilder
{
	/** Signification d'un symbole de la bibliotheque (vide -> identifiant brut). */
	SCENOLAYOUT_API FString SymbolMeaning(const FString& SymbolId);

	/** Symboles presents dans la scene, du plus utilise au moins utilise. */
	SCENOLAYOUT_API void BuildSymbols(const FScenoScene& Scene, TArray<FScenoLegendSymbol>& OutSymbols);

	/**
	 * Fixtures du patch dans l'ordre de la base.
	 * @param LayerIds filtre par calque ; vide = tous les calques.
	 */
	SCENOLAYOUT_API bool BuildFixtures(FScenoDatabase& Database, const FString& ProjectId,
		const TArray<FString>& LayerIds, TArray<FScenoLegendFixture>& OutFixtures, FString& OutError);

	/** Construit la legende complete ; avec un filtre de calque, les symboles sont recomptes. */
	SCENOLAYOUT_API bool Build(FScenoDatabase& Database, const FString& ProjectId,
		const FScenoScene& Scene, const TArray<FString>& LayerIds, FScenoLegend& OutLegend, FString& OutError);
}
