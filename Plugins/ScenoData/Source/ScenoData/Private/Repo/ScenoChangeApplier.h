// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"

class FScenoDatabase;

/**
 * Application directe d'un change set (valeurs anciennes ou nouvelles) en base.
 *
 * Reserve a l'undo/redo : les commandes metier, elles, passent par les repositories. Une seule
 * transaction couvre tout le change set ; un champ inconnu annule l'ensemble.
 */
namespace ScenoChangeApplier
{
	bool Apply(FScenoDatabase& Database, const FScenoChangeSet& ChangeSet, bool bUseOldValues, FString& OutError);
}
