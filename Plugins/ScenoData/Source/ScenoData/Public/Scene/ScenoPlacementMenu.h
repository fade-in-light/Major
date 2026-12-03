// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

/**
 * Etat du menu de placement (T13).
 *
 * Le menu affiche la bibliotheque de types ; ce filtre dit ce qui reste visible. La recherche
 * est decoupee en mots : chacun doit apparaitre dans le nom, le fabricant, la classe ou les
 * connecteurs du type, dans n'importe quel ordre. Les filtres fabricant et classe sont des
 * egalites exactes ; une valeur vide veut dire « tous ».
 */
struct SCENODATA_API FScenoPlacementFilter
{
	FString Query;
	FString Manufacturer;
	FString Category;
	/** N'afficher que les favoris. */
	bool bFavoritesOnly = false;
	/** Identifiants de types favoris, persistes hors base. */
	TSet<FString> Favorites;
};

/**
 * Logique du menu de placement, sans Slate ni viewport : tout est testable.
 *
 * L'ordre du menu est significatif — favoris d'abord, puis nom — et c'est ce que le client
 * utilise pour numeroter ses lignes : clic et selection clavier retombent donc sur le meme type.
 */
namespace ScenoPlacementMenu
{
	/** Lettre, chiffre, espace, tiret ou point : ce qui peut entrer dans une recherche. */
	SCENODATA_API bool IsSearchableCharacter(TCHAR Character);

	SCENODATA_API bool Matches(const FScenoFixtureTypeRow& Type, const FScenoPlacementFilter& Filter);

	/** Indices retenus, favoris d'abord puis par nom puis par identifiant. */
	SCENODATA_API int32 CollectMatches(const TArray<FScenoFixtureTypeRow>& Types,
		const FScenoPlacementFilter& Filter, TArray<int32>& OutIndices);

	/** Fabricants distincts, tries sans tenir compte de la casse. */
	SCENODATA_API void CollectManufacturers(const TArray<FScenoFixtureTypeRow>& Types,
		TArray<FString>& OutValues);

	SCENODATA_API void CollectCategories(const TArray<FScenoFixtureTypeRow>& Types,
		TArray<FString>& OutValues);

	/** Cycle « tous » -> premiere valeur -> ... -> derniere -> « tous ». */
	SCENODATA_API FString CycleFacet(const TArray<FString>& Values, const FString& Current);

	/** « Fabricant : tous » ou « Fabricant : Sceno ». */
	SCENODATA_API FString DescribeFacet(const TCHAR* Label, const FString& Value);

	/** « 12 / 40 modeles » (ou « aucun modele » si le total est nul). */
	SCENODATA_API FString DescribeCount(int32 Matches, int32 Total);

	/** Fiche technique affichee sous la liste : classe, dimensions, poids, puissance, canaux. */
	SCENODATA_API void DescribeType(const FScenoFixtureTypeRow& Type, TArray<FString>& OutLines);

	/** `Saved/ScenoPlacementFavorites.json`. */
	SCENODATA_API FString GetFavoritesPath();

	/**
	 * Lit les favoris. Un fichier absent n'est pas une erreur : l'ensemble revient vide.
	 * Un fichier present mais invalide est signale (`OutError`) et laisse l'ensemble vide.
	 */
	SCENODATA_API bool LoadFavorites(const FString& Path, TSet<FString>& OutFavorites,
		FString& OutError);

	/** Ecrit les favoris (fichier temporaire puis renommage), tries pour un diff lisible. */
	SCENODATA_API bool SaveFavorites(const FString& Path, const TSet<FString>& Favorites,
		FString& OutError);

	/** @return true si l'identifiant est desormais favori. */
	SCENODATA_API bool ToggleFavorite(TSet<FString>& Favorites, const FString& TypeId);
}
