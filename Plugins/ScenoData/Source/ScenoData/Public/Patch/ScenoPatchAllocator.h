// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** Une fixture a placer : footprint connu (0 = inconnu, traite comme 1). */
struct SCENODATA_API FScenoPatchSlot
{
	FString FixtureId;
	int32 Universe = 1;
	int32 Address = 1;
	int32 Footprint = 0;
};

/** Resultat d'attribution pour une fixture. */
struct SCENODATA_API FScenoPatchAssignment
{
	FString FixtureId;
	int32 Universe = 0;
	int32 Address = 0;
	bool bAssigned = false;
	FString Reason;
};

/**
 * Allocateur de patch DMX (E11) : deterministe, sans base ni Slate, donc testable seul.
 *
 * Regles :
 *  - un footprint nul ou negatif vaut 1 canal (un type inconnu occupe quand meme une place) ;
 *  - une fixture doit tenir entierement dans un univers : adresse + footprint - 1 <= 512 ;
 *  - « premier trou libre » : univers croissants, puis adresses croissantes, sans optimiser ;
 *  - les demandes sont traitees dans l'ordre recu et s'occupent au fur et a mesure : deux
 *    demandes ne peuvent pas obtenir la meme place.
 *
 * L'etendue d'univers par defaut est 1..8 (limite demandee par l'etape) mais reste
 * parametrable : les univers 9..32 existent dans la base et ne doivent pas etre interdits.
 */
class SCENODATA_API FScenoPatchAllocator
{
public:
	static constexpr int32 SlotsPerUniverse = 512;
	static constexpr int32 DefaultFirstUniverse = 1;
	static constexpr int32 DefaultLastUniverse = 8;

	explicit FScenoPatchAllocator(int32 InFirstUniverse = DefaultFirstUniverse,
		int32 InLastUniverse = DefaultLastUniverse);

	void Clear();

	int32 GetFirstUniverse() const { return FirstUniverse; }
	int32 GetLastUniverse() const { return LastUniverse; }

	/** Marque les canaux d'une plage. @return false si la plage ne tient pas dans un univers. */
	bool Occupy(int32 Universe, int32 Address, int32 Footprint);

	/** @return true si toute la plage est libre (et dans un univers de l'etendue). */
	bool IsFree(int32 Universe, int32 Address, int32 Footprint) const;

	/** Premier trou libre ; occupe la place si `bOccupy`. */
	bool FindFree(int32 Footprint, int32& OutUniverse, int32& OutAddress, bool bOccupy = true);

	/** Attribue une place a chaque demande, dans l'ordre ; meme taille en sortie. */
	TArray<FScenoPatchAssignment> AutoPatch(const TArray<FScenoPatchSlot>& Requests);

	/** Identifiants des fixtures qui se chevauchent, tries et sans doublon. */
	static TArray<FString> Conflicts(const TArray<FScenoPatchSlot>& Fixtures);

	/** Footprint effectif : 0 ou negatif -> 1, borne a 512. */
	static int32 EffectiveFootprint(int32 Footprint);

	/** Vrai si une place occupee par [Address, Address+Footprint-1] est deja prise. */
	static bool Overlaps(int32 LeftAddress, int32 LeftFootprint, int32 RightAddress, int32 RightFootprint);

private:
	bool InRange(int32 Universe) const;

	int32 FirstUniverse;
	int32 LastUniverse;
	/** Un octet par canal : 1 = occupe. Taille = universettes * 512. */
	TArray<uint8> Used;
};
