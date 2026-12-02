// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** Une spec GDTF rencontree dans un fichier MVR, avec sa presence en bibliotheque. */
struct SCENOCAD_API FScenoMvrPreviewSpec
{
	FString Spec;
	int32 Count = 0;
	/** Le spec correspond a un type de la bibliotheque du projet. */
	bool bKnown = false;
};

/**
 * Apercu d'un fichier MVR avant import (E13).
 *
 * Lire le fichier sans rien ecrire : le dialogue d'import annonce ce qui va entrer (fixtures,
 * univers, calques), ce qui manquera (specs GDTF inconnues) et ce qui posera probleme (adresses
 * en double), avant que la moindre ligne ne soit ecrite. L'import reste tout ou rien ;
 * l'apercu, lui, ne touche jamais la base.
 */
struct SCENOCAD_API FScenoMvrPreview
{
	bool bSucceeded = false;
	FString Error;

	int32 Fixtures = 0;
	int32 Layers = 0;
	TArray<int32> Universes;
	TArray<FScenoMvrPreviewSpec> Specs;
	/** Paires (univers, adresse) portees par plus d'une fixture : a arbitrer avant import. */
	int32 DuplicateAddresses = 0;
	double ParseMs = 0.0;

	int32 UnknownSpecCount() const;
	/** « 146 fixtures · 25 calques · 8 univers · 0 adresse en double · 103 ms ». */
	FString Summary() const;
};

namespace ScenoMvrPreview
{
	/**
	 * Lit un `.mvr` (ZIP ou XML) et compte, sans ecrire.
	 * @param KnownTypeNames noms de types de la bibliotheque : un spec qui en porte un est connu.
	 */
	SCENOCAD_API FScenoMvrPreview Analyze(const FString& FilePath, const TArray<FString>& KnownTypeNames);
}
