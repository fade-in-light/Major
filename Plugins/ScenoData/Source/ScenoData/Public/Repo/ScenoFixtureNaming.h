// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Convention de nommage des fixtures (etape E02, decision D4).
 *
 * Trois identifiants coexistent, et il ne faut pas les confondre :
 *  - `FScenoFixture::Id` : identite metier, GUID stable, persistee en base ;
 *  - `TypeId` : identifiant de palette (`moving-head`, `par-led`, `profile`, `strobe`) ;
 *  - label d'acteur Unreal : representation dans l'editeur, derivee des deux premiers.
 *
 * Le label est **derive**, jamais saisi : `Fixture_<type>_<id tronque a 8>`.
 * Il est stable d'une session a l'autre (meme fixture = meme label), ce qui permet
 * de retrouver un acteur deja cree au lieu d'en empiler un second.
 *
 * Exemple : type `moving-head`, id `3f2a1b0c-9f1e-4a2b-8c3d-0123456789ab`
 *           -> label `Fixture_moving-head_3f2a1b0c`
 *
 * Limite assumee : le suffixe fait 8 caracteres alphanumeriques, soit 32 bits ;
 * deux fixtures ne peuvent etre confondues que si leurs identifiants partagent
 * leurs 8 premiers caracteres utiles. Le doublon eventuel ne concerne que
 * l'affichage : l'identite metier reste le GUID complet.
 */
namespace ScenoFixtureNaming
{
	/** Nombre de caracteres alphanumeriques de l'identifiant utilises dans le label. */
	static constexpr int32 IdSuffixLength = 8;

	/** Longueur des anciens suffixes : le compteur d'affichage tenait sur 2 chiffres. */
	static constexpr int32 LegacySuffixLength = 2;

	/** Prefixe commun a tous les labels de fixtures. */
	static const TCHAR* const LabelPrefix = TEXT("Fixture_");

	/**
	 * Partie identifiant du label : caracteres alphanumeriques de `FixtureId`,
	 * tronques a `IdSuffixLength`. `unknown` si l'identifiant n'en contient aucun.
	 *
	 * Pour un GUID au format `DigitsWithHyphens`, le resultat est identique au
	 * `Id.Left(8)` historique : les labels deja en scene ne changent pas.
	 */
	SCENODATA_API FString IdSuffix(const FString& FixtureId);

	/** Label stable et complet : `Fixture_<type>_<suffixe>`. */
	SCENODATA_API FString MakeLabel(const FString& TypeId, const FString& FixtureId);

	/**
	 * Vrai si le label respecte la convention. Sert de garde-fou aux tests et aux
	 * outils qui fabriquent des labels a la main.
	 */
	SCENODATA_API bool IsWellFormed(const FString& Label);

	/**
	 * Jeton de type tel qu'il figure dans un label : normalise (espaces, `/`, `\` et `_`
	 * remplaces par `-` ; vide -> `fixture`). Sert de cle d'index aux appelants.
	 */
	SCENODATA_API FString TypeToken(const FString& TypeId);

	/**
	 * Vrai si le label suit l'ancienne convention (`Fixture_<type>_<compteur>` :
	 * exactement 2 chiffres apres le dernier `_`).
	 */
	SCENODATA_API bool IsLegacyLabel(const FString& Label);

	/**
	 * Type porte par un ancien label, ou chaine vide si le label n'en est pas un.
	 * Permet d'indexer les anciens acteurs par type en un seul parcours du monde.
	 */
	SCENODATA_API FString LegacyTypeToken(const FString& Label);

	/**
	 * Cet ancien label designe-t-il cette fixture ? Meme type et position a la
	 * tolerance (centimetres des deux cotes). Sert a reprendre un acteur cree avant
	 * la convention au lieu d'en empiler un second.
	 */
	SCENODATA_API bool IsLegacyLabelFor(const FString& Label, const FString& TypeId,
		const FVector& ActorLocationCm, const FVector& FixtureLocationCm,
		double ToleranceCm = 1.0);
}
