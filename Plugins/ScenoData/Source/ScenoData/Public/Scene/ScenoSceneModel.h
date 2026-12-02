// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoDatabase;

/**
 * Organisation de scene (E12) : calques, affectation des fixtures, visibilite.
 *
 * Deux hierarchies a ne pas confondre :
 *  - **calque** = appartenance unique et logique (ou la fixture est rangee : sol, pont 2...) ;
 *  - **entite de scene** (`UScenoSceneSubsystem`) = appartenance spatiale (une fixture accrochee
 *    a un truss suit le truss). Un calque ne deplace rien.
 *
 * Regles tenues ici :
 *  - un calque cache (`bVisible = false`) masque ses fixtures sans les desaffecter ;
 *  - un calque verrouille (`bLocked`) n'est pas editable : `AssignFixtures`, `Rename` et
 *    `Delete` le refusent, avec un message ;
 *  - supprimer un calque contenant des fixtures est refuse : il faut d'abord les deplacer,
 *    sinon elles deviendraient invisibles sans appartenance.
 */
class SCENODATA_API FScenoSceneModel
{
public:
	explicit FScenoSceneModel(FScenoDatabase& InDatabase) : Database(InDatabase) {}

	TArray<FScenoLayer> GetLayers(const FString& ProjectId);
	bool CreateLayer(FScenoLayer& InOutLayer);
	bool GetLayer(const FString& LayerId, FScenoLayer& OutLayer);

	bool RenameLayer(const FString& LayerId, const FString& Name, FString& OutError);
	bool SetLayerVisible(const FString& LayerId, bool bVisible, FString& OutError);
	bool SetLayerLocked(const FString& LayerId, bool bLocked, FString& OutError);
	bool SetLayerOrder(const FString& LayerId, int32 SortOrder, FString& OutError);
	/** Couleur `#RRGGBB` ; toute autre forme est refusee. */
	bool SetLayerColor(const FString& LayerId, const FString& Color, FString& OutError);

	/** Refuse si le calque contient encore des fixtures. */
	bool DeleteLayer(const FString& LayerId, FString& OutError);

	/** Rangement des fixtures (calque cible valide et non verrouille). @return nombre deplacees. */
	int32 AssignFixtures(const TArray<FString>& FixtureIds, const FString& LayerId, FString& OutError);

	/** Fixtures du projet dont le calque est visible (une fixture sans calque est visible). */
	TArray<FScenoFixture> VisibleFixtures(const FString& ProjectId);

	static bool IsValidColor(const FString& Color);
	static bool IsFixtureVisible(const FScenoFixture& Fixture, const TMap<FString, FScenoLayer>& Layers);

private:
	FScenoDatabase& Database;
};
