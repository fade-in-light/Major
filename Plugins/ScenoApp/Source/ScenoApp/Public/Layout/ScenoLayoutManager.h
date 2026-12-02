// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"

/** Zone d'accueil d'un panneau : les quatre zones de la fenetre principale. */
enum class EScenoPanelArea : uint8
{
	Left,
	Center,
	Right,
	Bottom
};

struct SCENOAPP_API FScenoPanelDescriptor
{
	FName Id;
	FText Title;
	EScenoPanelArea Area = EScenoPanelArea::Center;

	FScenoPanelDescriptor() = default;
	FScenoPanelDescriptor(FName InId, const FText& InTitle, EScenoPanelArea InArea)
		: Id(InId), Title(InTitle), Area(InArea) {}
};

/**
 * Disposition des quatre panneaux de la fenetre principale (E04).
 *
 * Deux responsabilites, volontairement separees :
 *  - `BuildLayout` produit la disposition reelle consommee par `FTabManager`
 *    (dock, onglets, tailles) ;
 *  - `SerializePanels` / `DeserializePanels` decrivent la disposition dans un format
 *    compact et verifiable sans fenetre (journal de demarrage, reinitialisation).
 *
 * La persistance entre deux lancements est confiee a `FLayoutSaveRestore` (taille des
 * zones, ordre des onglets) ; ce modele decrit les panneaux, pas la geometrie.
 * Une disposition relue est refusee si un panneau manque, est duplique ou porte une
 * zone inconnue : on prefere la disposition par defaut a un dock incoherent.
 */
class SCENOAPP_API FScenoLayoutManager
{
public:
	static const FName SceneExplorerPanelId;
	static const FName ViewportPanelId;
	static const FName InspectorPanelId;
	static const FName TimelinePanelId;
	static const FName LayoutName;

	/** Les quatre zones de `EScenoPanelArea`, dans l'ordre de l'enumeration. */
	static int32 NumAreas();

	FScenoLayoutManager();

	const TArray<FScenoPanelDescriptor>& GetPanels() const { return Panels; }

	/** Ordre de reference, utilise si aucune disposition n'a ete sauvegardee. */
	static const TArray<FName>& CanonicalPanelOrder();

	/** Disposition FTabManager : gauche, centre, droite, bas. */
	TSharedRef<FTabManager::FLayout> BuildLayout() const;

	/** "Id@zone;Id@zone;..." — ordre stable, zones numerotees comme l'enumeration. */
	FString SerializePanels() const;

	/** Refuse toute disposition incomplete ou incoherente, en expliquant pourquoi. */
	bool DeserializePanels(const FString& Serialized, FString& OutError);

private:
	TArray<FScenoPanelDescriptor> Panels;
};
