// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FScenoDatabase;

/**
 * Boite englobante d'un element de scene (fixture, structure).
 *
 * Le moteur de projection ne travaille que sur cette geometrie simplifiee : c'est elle qui rend le
 * HLR et la generation d'un plan de 500 fixtures tenables en quelques dizaines de millisecondes.
 * Unites : centimetres, repere Unreal (Z vers le haut).
 */
struct SCENOVECTOR_API FScenoBoxInstance
{
	FString Id;
	FVector Center = FVector::ZeroVector;
	/** Demi-tailles (cm). */
	FVector Extent = FVector(20.0, 20.0, 30.0);
	double YawDeg = 0.0;
	/** Symbole 2D insere pour cet element (vide = pas de symbole). */
	FString SymbolId = TEXT("projector_par");
	/** Etiquette papier : nom, univers/adresse DMX. */
	FString Label;
	bool bStructure = false;
};

/** Liaison par cable entre deux fixtures (tracee uniquement sur le plan). */
struct SCENOVECTOR_API FScenoCableRun
{
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
};

/** Scene minimale consommee par le moteur de projection. */
struct SCENOVECTOR_API FScenoScene
{
	TArray<FScenoBoxInstance> Boxes;
	TArray<FScenoCableRun> Cables;

	void AddFixture(const FString& Id, const FVector& Location, double YawDeg,
		const FString& SymbolId, const FString& Label);
	void AddStructure(const FString& Id, const FVector& Center, const FVector& Extent);
	FBox GetBounds() const;
};

/**
 * Construit la scene d'un projet depuis la base unifiee (etape 11).
 *
 * Les fixtures viennent de `fixture` (position, rotation, univers/adresse) et les cables de
 * `cable`. Le volume d'une fixture est estime (pas de GDTF dans cette etape) : demi-tailles
 * (20, 20, 30) cm, documente dans le rapport.
 */
SCENOVECTOR_API bool ScenoLoadSceneFromDatabase(FScenoDatabase& Database, const FString& ProjectId,
	FScenoScene& OutScene, FString& OutError);
