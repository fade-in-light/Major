// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Etat de patch d'un projecteur (E09), sans UObject ni monde.
 *
 * C'est la partie de `AScenoFixtureActor` qui doit rester testable sans viewport : validation
 * d'un patch DMX, affichage `univers/adresse` et fabrication d'etiquette `MH-01`. L'acteur
 * ne fait que porter ce struct dans des `UPROPERTY` et deleguer.
 */
struct SCENOCORE_API FScenoFixtureActorState
{
	static constexpr int32 MinUniverse = 1;
	/** Meme limite que les commandes (`ScenoCommand.cpp`) : montre reelle, pas visualiseur. */
	static constexpr int32 MaxUniverse = 512;
	static constexpr int32 MinAddress = 1;
	static constexpr int32 MaxAddress = 512;

	FString FixtureId;
	FString TypeId;
	FString DmxMode;
	int32 Universe = MinUniverse;
	int32 Address = MinAddress;
	bool bLocked = false;

	/** Univers dans 1..32, adresse dans 1..512, un type renseigne. */
	bool IsValidPatch(FString& OutError) const;

	/** "1/17" : le format des listings de patch. */
	FString PatchString() const;

	/** Nombre de canaux occupes, si le mode est un nombre ; 0 sinon (inconnu ici). */
	int32 FootprintFromMode() const;

	/**
	 * Etiquette `PREFIX-NN` : `MH`, index 0 -> `MH-01`, index 99 -> `MH-100`.
	 * Un prefixe vide devient `FX` ; un prefixe est tronque a 4 caracteres.
	 */
	static FString FormatLabel(const FString& ShortName, int32 Index);

	/**
	 * Prefixe tire d'un identifiant de type : `type.moving_head` -> `MH`, `type.movinghead` -> `MO`,
	 * `fixture.wash` -> `WA`. Les segments generiques (`type`, `fixture`, `gdtf`...) et les
	 * segments purement numeriques sont ignores : sans cela, tous les types `type.*`
	 * donneraient la meme etiquette `TYPE-01`.
	 */
	static FString PrefixFromTypeId(const FString& TypeId);

	/** Etiquette de cet etat pour un index donne. */
	FString BuildLabel(int32 Index) const;
};
