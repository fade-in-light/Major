// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/**
 * Bibliotheque d'accessoires d'un projet et chargement par fixture (E15).
 *
 * Deux niveaux distincts :
 *  - `accessory` : la fiche de bibliotheque (gobo, gelatine, diffuseur, iris) avec ses
 *    valeurs de rendu et de photometrie ;
 *  - `fixture_accessory` : ce qu'une fixture porte, par emplacement 1..4.
 *
 * Une fiche de bibliotheque n'est pas une instance : supprimer une fiche encore portee
 * laisserait des emplacements pointant dans le vide, donc les commandes le refusent.
 */
class SCENODATA_API FScenoAccessoryRepo
{
public:
	explicit FScenoAccessoryRepo(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	static constexpr int32 NumSlots = 4;

	bool Create(FScenoAccessory& InOutAccessory);
	bool Update(const FScenoAccessory& Accessory);
	bool GetById(const FString& Id, FScenoAccessory& OutAccessory);
	bool Delete(const FString& Id);
	TArray<FScenoAccessory> ListByProject(const FString& ProjectId);

	/** Emplacement occupe par une fixture (1..4). @return false si l'emplacement est libre. */
	bool GetFixtureSlot(const FString& FixtureId, int32 Slot, FString& OutAccessoryId);

	/** Pose un accessoire sur un emplacement, en remplacant l'ancien. */
	bool SetFixtureSlot(const FString& FixtureId, int32 Slot, const FString& AccessoryId);
	bool ClearFixtureSlot(const FString& FixtureId, int32 Slot);

	/** Accessoires d'une fixture, emplacement par emplacement (1..4). */
	TArray<FScenoAccessory> ListForFixture(const FString& FixtureId);

	/** Nombre de fixtures portant cette fiche : pour refuser une suppression dangereuse. */
	int32 CountFixtureUses(const FString& AccessoryId);

private:
	FScenoDatabase& Database;
};
